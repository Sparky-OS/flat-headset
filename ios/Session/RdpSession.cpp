// SPDX-License-Identifier: GPL-3.0-or-later
#include "RdpSession.hpp"
#include "EyeScaler.hpp"
#include "GdiFrames.hpp"
#include "PictureFit.hpp"
#include "SessionLog.hpp"
#include <freerdp/client.h>
#include <freerdp/client/channels.h>
#include <freerdp/client/cmdline.h>
#include <freerdp/client/rdpgfx.h>
#include <freerdp/dvc.h>
#include <freerdp/freerdp.h>
#include <freerdp/error.h>
#include <freerdp/gdi/gdi.h>
#include <freerdp/graphics.h>
#include <winpr/stream.h>
#include <winpr/synch.h>
#include <winpr/wlog.h>
#include <openssl/crypto.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
namespace flatheadset {
namespace {
// FreeRDP's own warnings and errors go to the receiver's log, where the reason of a failed session is read afterwards;
// with WLOG_LEVEL set (a debugging run) every line it prints goes there. Without an open log they go to stderr.
BOOL coreLine(const wLogMessage* message) {
    static const bool all=std::getenv("WLOG_LEVEL")!=nullptr;
    if(!message || !message->TextString || (!all && message->Level<WLOG_WARN))return TRUE;
    const std::string line=std::string("FreeRDP ")+(message->Level>=WLOG_ERROR?"error":message->Level==WLOG_WARN?"warning":"note")+
        " ["+(message->FunctionName?message->FunctionName:"")+"] "+message->TextString;
    if(!SessionLog::shared().write(line))std::fprintf(stderr,"%s\n",line.c_str());
    return TRUE;
}
BOOL coreOther(const wLogMessage*){return TRUE;}
bool captureCoreLog() {
    wLogCallbacks callbacks{};callbacks.data=coreOther;callbacks.image=coreOther;callbacks.message=coreLine;callbacks.package=coreOther;
    auto* root=WLog_GetRoot();
    const bool captured=root && WLog_SetLogAppenderType(root,WLOG_APPENDER_CALLBACK) && WLog_ConfigureAppender(WLog_GetLogAppender(root),"callbacks",&callbacks);
    if(!captured)SessionLog::shared().write("FreeRDP's own messages are not captured in this log");
    return captured;
}
const char* name(RdpSession::State state) {
    switch(state) {
        case RdpSession::State::Idle:return "idle";case RdpSession::State::Connecting:return "connecting";case RdpSession::State::Connected:return "connected";
        case RdpSession::State::CertificateRejected:return "certificate rejected";case RdpSession::State::Refused:return "refused";
        case RdpSession::State::Failed:return "failed";case RdpSession::State::Stopped:return "stopped";
    }
    return "unknown";
}
const char* name(RdpSession::Failure failure) {
    switch(failure) {
        case RdpSession::Failure::None:return "none";case RdpSession::Failure::Unreachable:return "the desktop service was not reached";
        case RdpSession::Failure::Security:return "the secure connection was not set up";case RdpSession::Failure::Timeout:return "the desktop did not start in time";
        case RdpSession::Failure::Size:return "the desktop offered has another size than the panel";case RdpSession::Failure::Closed:return "the computer closed the connection";
        case RdpSession::Failure::Codec:return "HEVC could not be used";case RdpSession::Failure::Other:return "another reason";
    }
    return "unknown";
}
std::int64_t milliseconds(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
}
struct RdpSession::Native {
    struct Context {rdpClientContext client;RdpSession* owner;};
    IWTSVirtualChannel* headsetChannel=nullptr; // Used only on FreeRDP's dynamic channel thread.
    // The H.264 path's fit of a desktop of another size (row 1034); used only on FreeRDP's update thread.
    EyeScaler eyeScaler;std::vector<std::uint8_t> fitted;bool fitFailedTold=false;
    static void headsetWrite(RdpSession* o,const std::vector<std::uint8_t>& reply) {
        auto* channel=o->native_->headsetChannel;
        if(reply.empty() || !channel)return;
        if(channel->Write(channel,static_cast<ULONG>(reply.size()),const_cast<BYTE*>(reply.data()),nullptr)!=CHANNEL_RC_OK)
            SessionLog::shared().write("headset video: the reply could not be sent");
    }
    // KRdp chooses the graphics pipeline's encoder when it confirms the capabilities, so the headset's ready reply
    // follows this confirmation (HeadsetVideo::graphicsConfirmed).
    static UINT graphicsCapsConfirmed(RdpgfxClientContext* gfx,const RDPGFX_CAPS_CONFIRM_PDU*) {
        auto* gdi=static_cast<rdpGdi*>(gfx->custom);
        if(!gdi || !gdi->context)return CHANNEL_RC_OK;
        auto* o=reinterpret_cast<Context*>(gdi->context)->owner;
        std::vector<std::uint8_t> reply;o->headset_->graphicsConfirmed(reply);headsetWrite(o,reply);
        return CHANNEL_RC_OK;
    }
    static void channelConnected(void*,const ChannelConnectedEventArgs* e) {
        if(e && e->name && std::string(e->name)==RDPGFX_DVC_CHANNEL_NAME && e->pInterface)
            static_cast<RdpgfxClientContext*>(e->pInterface)->CapsConfirm=graphicsCapsConfirmed;
    }
    // KRdp's headset video channel, as the Android receiver registers it: a FreeRDP generic dynamic channel
    // the client always offers, so the computer's HEVC offer is answered at once (declined while H.264 is chosen).
    struct HeadsetPlugin {GENERIC_DYNVC_PLUGIN base;rdpContext* context;};
    struct HeadsetCallback {GENERIC_CHANNEL_CALLBACK base;};
    static UINT headsetReceived(IWTSVirtualChannelCallback* iface,wStream* stream) {
        auto* callback=reinterpret_cast<HeadsetCallback*>(iface);
        auto* plugin=reinterpret_cast<HeadsetPlugin*>(callback->base.plugin);
        auto* o=reinterpret_cast<Context*>(plugin->context)->owner;
        o->native_->headsetChannel=callback->base.channel;
        if(o->headset_->state()==HeadsetVideo::State::Failed)return CHANNEL_RC_OK; // Already stopped and told.
        const auto* data=static_cast<const BYTE*>(Stream_ConstPointer(stream));const size_t size=Stream_GetRemainingLength(stream);
        std::vector<std::uint8_t> reply;
        const bool kept=o->headset_->receive(data,size,reply);
        if(!kept && size>=HeadsetVideo::HeaderSize) {
            // The computer is told to stop the HEVC stream, then the session ends and the person is told why.
            // After an any-size offer the stop carries the reason and what this phone takes (HeadsetVideo::failedStop).
            o->headset_->failedStop(data,reply);
        }
        headsetWrite(o,reply);
        if(!kept)o->headsetFailed();
        return CHANNEL_RC_OK; // This channel never aborts ordinary RDP by itself; a failure ends the session through the owner.
    }
    static UINT headsetClosed(IWTSVirtualChannelCallback* iface) {
        auto* callback=reinterpret_cast<HeadsetCallback*>(iface);
        auto* plugin=reinterpret_cast<HeadsetPlugin*>(callback->base.plugin);
        if(plugin && plugin->context){auto* o=reinterpret_cast<Context*>(plugin->context)->owner;if(o->native_->headsetChannel==callback->base.channel)o->native_->headsetChannel=nullptr;}
        free(iface);return CHANNEL_RC_OK;
    }
    static UINT headsetInitialize(GENERIC_DYNVC_PLUGIN* base,rdpContext* context,rdpSettings*){reinterpret_cast<HeadsetPlugin*>(base)->context=context;return CHANNEL_RC_OK;}
    static UINT headsetEntry(IDRDYNVC_ENTRY_POINTS* entry) {
        static IWTSVirtualChannelCallback callbacks=[]{IWTSVirtualChannelCallback c{};c.OnDataReceived=headsetReceived;c.OnClose=headsetClosed;return c;}();
        return freerdp_generic_DVCPluginEntry(entry,"com.freerdp.channels.headsetvideo","org.sparky.Headset.Video1",
            sizeof(HeadsetPlugin),sizeof(HeadsetCallback),&callbacks,headsetInitialize,nullptr);
    }
    static PVIRTUALCHANNELENTRY headsetProvider(LPCSTR name,LPCSTR subsystem,LPCSTR type,DWORD flags) {
        if(name && std::string(name)=="headsetvideo")return reinterpret_cast<PVIRTUALCHANNELENTRY>(headsetEntry);
        if(name && std::string(name)=="stereopose")return reinterpret_cast<PVIRTUALCHANNELENTRY>(poseEntry);
        return freerdp_channels_load_static_addin_entry(name,subsystem,type,flags);
    }
    // iStereoVR's pose channel, as the Android arm's plugin registers it ("com.freerdp.channels.stereopose" carrying
    // Sparky.StereoDroid.Pose.1). FreeRDP 3.28.0 has no per-plugin concurrency limit (it came with 3.32.2), so the plain
    // generic entry is used; the Android arm's overlay asks for freerdp_generic_DVCPluginEntryWithOptions with
    // MULTI_INSTANCE, which FreeRDP has from 3.33.0 (commit 5b3adfff3).
    // Data is handed over at once and never answered here: the pose worker writes, outside this callback.
    struct PosePlugin {GENERIC_DYNVC_PLUGIN base;rdpContext* context;};
    struct PoseCallback {GENERIC_CHANNEL_CALLBACK base;};
    static RdpSession* poseOwner(IWTSVirtualChannelCallback* iface) {
        auto* callback=reinterpret_cast<PoseCallback*>(iface);
        auto* plugin=reinterpret_cast<PosePlugin*>(callback->base.plugin);
        return plugin && plugin->context?reinterpret_cast<Context*>(plugin->context)->owner:nullptr;
    }
    static UINT poseOpened(IWTSVirtualChannelCallback* iface) {
        auto* o=poseOwner(iface);auto* channel=reinterpret_cast<PoseCallback*>(iface)->base.channel;
        if(!o || !o->pose_ || !channel)return CHANNEL_RC_OK;
        o->pose_->opened(channel,[channel](const std::vector<std::uint8_t>& m){
            return channel->Write(channel,static_cast<ULONG>(m.size()),const_cast<BYTE*>(m.data()),nullptr)==CHANNEL_RC_OK;});
        return CHANNEL_RC_OK;
    }
    static UINT poseReceived(IWTSVirtualChannelCallback* iface,wStream* stream) {
        auto* o=poseOwner(iface);
        if(o && o->pose_)o->pose_->received(reinterpret_cast<PoseCallback*>(iface)->base.channel,static_cast<const BYTE*>(Stream_ConstPointer(stream)),Stream_GetRemainingLength(stream));
        return CHANNEL_RC_OK;
    }
    static UINT poseClosed(IWTSVirtualChannelCallback* iface) {
        auto* o=poseOwner(iface);
        if(o && o->pose_)o->pose_->closed(reinterpret_cast<PoseCallback*>(iface)->base.channel);
        free(iface);return CHANNEL_RC_OK;
    }
    static UINT poseInitialize(GENERIC_DYNVC_PLUGIN* base,rdpContext* context,rdpSettings*){reinterpret_cast<PosePlugin*>(base)->context=context;return CHANNEL_RC_OK;}
    static UINT poseEntry(IDRDYNVC_ENTRY_POINTS* entry) {
        static IWTSVirtualChannelCallback callbacks=[]{IWTSVirtualChannelCallback c{};c.OnDataReceived=poseReceived;c.OnOpen=poseOpened;c.OnClose=poseClosed;return c;}();
        return freerdp_generic_DVCPluginEntry(entry,"com.freerdp.channels.stereopose",pose::ChannelName,
            sizeof(PosePlugin),sizeof(PoseCallback),&callbacks,poseInitialize,nullptr);
    }
    rdpContext* context=nullptr;
    static RdpSession* owner(freerdp* f){return reinterpret_cast<Context*>(f->context)->owner;}
    static int certificate(freerdp* f,const BYTE* pem,size_t length,const char* host,UINT16 port,DWORD flags) {
        if(!pem || !host || length>65536)return 0;
        return owner(f)->verifyPeer(std::string(reinterpret_cast<const char*>(pem),length),host,port,flags)?2:0;
    }
    static BOOL redirect(freerdp*){return FALSE;}
    static SSIZE_T retry(freerdp*,const char*,size_t,void*){return -1;}
    static BOOL authenticate(freerdp*,char**,char**,char**,rdp_auth_reason){return FALSE;}
    static BOOL preConnect(freerdp* f) {
        auto* o=owner(f);if(o->stopped_ || !o->grant_->valid())return FALSE;
        if(PubSub_SubscribeChannelConnected(f->context->pubSub,freerdp_client_OnChannelConnectedEventHandler)<0 ||
           PubSub_SubscribeChannelDisconnected(f->context->pubSub,freerdp_client_OnChannelDisconnectedEventHandler)<0 ||
           PubSub_SubscribeChannelConnected(f->context->pubSub,channelConnected)<0)return FALSE;
        const char* headset[]={"headsetvideo"};
        if(freerdp_register_addin_provider(headsetProvider,0)!=CHANNEL_RC_OK || !freerdp_client_add_dynamic_channel(f->context->settings,1,headset))return FALSE;
        // The pose channel is offered only by iStereoVR's session: the flat mode never carries head tracking.
        const char* stereopose[]={"stereopose"};
        if(o->pose_ && !freerdp_client_add_dynamic_channel(f->context->settings,1,stereopose))return FALSE;
        return freerdp_client_load_addins(f->context->channels,f->context->settings);
    }
    static BOOL resize(rdpContext* c) {
        auto* o=reinterpret_cast<Context*>(c)->owner;
        // A desktop of the panel's size is shown as it is; one of another size (a server whose stream follows a mode
        // change, row 1034) is fitted, each eye by one factor in its half (Frames::publish), as the HEVC path does.
        const UINT32 width=freerdp_settings_get_uint32(c->settings,FreeRDP_DesktopWidth),height=freerdp_settings_get_uint32(c->settings,FreeRDP_DesktopHeight);
        const std::string panel=std::to_string(o->grant_->width_)+"x"+std::to_string(o->grant_->height_),desktop=std::to_string(width)+"x"+std::to_string(height);
        EyeFit fit;
        if(!fitEye(width,height,static_cast<std::uint32_t>(o->grant_->width_),static_cast<std::uint32_t>(o->grant_->height_),fit)) {
            o->sizeRefused_=true;
            SessionLog::shared().write("desktop of "+desktop+" refused: it does not split into two eyes (the panel is "+panel+")");
            return FALSE;
        }
        if(width!=static_cast<UINT32>(o->grant_->width_) || height!=static_cast<UINT32>(o->grant_->height_))
            SessionLog::shared().write("desktop of "+desktop+" fitted to the panel of "+panel+": each eye "+std::to_string(fit.width)+"x"+std::to_string(fit.height)+" at "+std::to_string(fit.x)+","+std::to_string(fit.y));
        o->desktopSize_=(static_cast<std::uint64_t>(width)<<32)|height;
        if(c->gdi && (static_cast<UINT32>(c->gdi->width)!=width || static_cast<UINT32>(c->gdi->height)!=height))return gdi_resize(c->gdi,width,height);
        return TRUE;
    }
    static BOOL beginPaint(rdpContext* c) {return beginGdiPaint(c->gdi);}
    static BOOL endPaint(rdpContext* c) {
        auto* o=reinterpret_cast<Context*>(c)->owner;
        if(o->stopped_ || !o->grant_->valid())return FALSE;
        auto& n=*o->native_;
        const auto panelWidth=static_cast<std::uint32_t>(o->grant_->width_),panelHeight=static_cast<std::uint32_t>(o->grant_->height_);
        return endGdiPaint(c->gdi,*o->frames_,panelWidth,panelHeight,[&](const std::uint8_t* pixels,std::size_t stride,std::uint32_t width,std::uint32_t height)
            -> const std::vector<std::uint8_t>* {
            if(n.eyeScaler.fit(pixels,stride,width,height,panelWidth,panelHeight,n.fitted))return &n.fitted;
            if(!n.fitFailedTold){n.fitFailedTold=true;SessionLog::shared().write("desktop of "+std::to_string(width)+"x"+std::to_string(height)+" could not be fitted to the panel");}
            return nullptr;
        });
    }
    static BOOL softwarePermission(void* user,H264_SOFTWARE_REASON reason) {
        auto* o=static_cast<RdpSession*>(user);
        if(o->stopped_ || !o->grant_->valid())return FALSE;
        if(reason==H264_SOFTWARE_QUERY)return o->decoderChoice_->state()==DecoderChoice::State::Software;
        if(reason!=H264_HARDWARE_INIT_FAILED && reason!=H264_HARDWARE_FORMAT_FAILED)return FALSE;
        const bool accepted=o->decoderChoice_->hardwareFailed(reason==H264_HARDWARE_INIT_FAILED?DecoderChoice::Failure::Initialization:DecoderChoice::Failure::Format);
        return accepted && !o->stopped_ && o->grant_->valid();
    }
    static BOOL postConnect(freerdp* f) {
        auto* o=owner(f);if(o->stopped_ || !o->grant_->valid() || !resize(f->context))return FALSE;
        if(!gdi_init(f,PIXEL_FORMAT_BGRA32))return FALSE;
        f->context->gdi->h264SoftwarePermission=softwarePermission;
        f->context->gdi->h264SoftwarePermissionUser=o;
        f->context->update->DesktopResize=resize;
        f->context->update->BeginPaint=beginPaint;f->context->update->EndPaint=endPaint;
        o->headset_->connected(milliseconds());
        if(o->pose_)o->pose_->connected(true);
        return TRUE;
    }
    static void postDisconnect(freerdp* f) {
        PubSub_UnsubscribeChannelConnected(f->context->pubSub,freerdp_client_OnChannelConnectedEventHandler);
        PubSub_UnsubscribeChannelDisconnected(f->context->pubSub,freerdp_client_OnChannelDisconnectedEventHandler);
        PubSub_UnsubscribeChannelConnected(f->context->pubSub,channelConnected);
        gdi_free(f);
    }
    ~Native(){if(context)freerdp_client_context_free(context);}
};
RdpSession::RdpSession(std::unique_ptr<SessionGrant> grant,HeadsetVideo::Codec codec,HeadsetVideo::DecoderFactory decoders,std::shared_ptr<PoseLink> pose)
    :native_(new Native),grant_(std::move(grant)),pose_(std::move(pose)) {
    if(!grant_ || !grant_->valid())throw std::runtime_error("No paired session grant");
    static const bool captured=captureCoreLog();(void)captured;
    frames_=std::make_shared<Frames>(grant_->width_,grant_->height_);
    decoderChoice_=std::make_shared<DecoderChoice>(frames_);
    if(!decoders)decoders=makeVideoToolboxHevcDecoder;
    headset_=std::make_shared<HeadsetVideo>(codec,frames_,grant_->width_,grant_->height_,std::move(decoders));
    SessionLog::shared().write(std::string("headset video: ")+HeadsetVideo::codecName(codec)+" chosen"+(codec==HeadsetVideo::Codec::Automatic?" (the default: HEVC when the computer offers it and this phone decodes it in hardware)":""));
    if(pose_)SessionLog::shared().write("head tracking: iStereoVR session, the pose channel is offered");
    RDP_CLIENT_ENTRY_POINTS entry{};entry.Size=sizeof(entry);entry.Version=RDP_CLIENT_INTERFACE_VERSION;
    entry.ContextSize=sizeof(Native::Context);
    native_->context=freerdp_client_context_new(&entry);
    if(!native_->context)throw std::runtime_error("RDP context failed");
    reinterpret_cast<Native::Context*>(native_->context)->owner=this;
    auto* f=native_->context->instance;auto* s=native_->context->settings;
    f->PreConnect=Native::preConnect;f->PostConnect=Native::postConnect;f->PostDisconnect=Native::postDisconnect;
    f->RetryDialog=Native::retry;f->Redirect=Native::redirect;f->VerifyX509Certificate=Native::certificate;f->AuthenticateEx=Native::authenticate;
    auto setBool=[&](FreeRDP_Settings_Keys_Bool key,BOOL v){if(!freerdp_settings_set_bool(s,key,v))throw std::runtime_error("RDP policy failed");};
    auto setNumber=[&](FreeRDP_Settings_Keys_UInt32 key,UINT32 v){if(!freerdp_settings_set_uint32(s,key,v))throw std::runtime_error("RDP policy failed");};
    auto setString=[&](FreeRDP_Settings_Keys_String key,const std::string& v){if(!freerdp_settings_set_string(s,key,v.c_str()))throw std::runtime_error("RDP policy failed");};
    setString(FreeRDP_ServerHostname,grant_->host_);setNumber(FreeRDP_ServerPort,grant_->port_);
    setString(FreeRDP_Username,grant_->username_);setString(FreeRDP_Password,grant_->password_);
    setNumber(FreeRDP_DesktopWidth,grant_->width_);setNumber(FreeRDP_DesktopHeight,grant_->height_);setNumber(FreeRDP_ColorDepth,32);
    setNumber(FreeRDP_TcpConnectTimeout,10000);setNumber(FreeRDP_AuthenticationLevel,2);
    // The desktop measures the link (round trip, bandwidth) on the message channel and paces its video by it,
    // and sends those requests whether or not the client offered the channel: a client without it is dropped
    // at the first one. So the receiver carries network auto-detect and the heartbeat, as the Android one does;
    // FreeRDP's client then registers the device channel, with no device redirected.
    for(auto key:{FreeRDP_NetworkAutoDetect,FreeRDP_SupportHeartbeatPdu})setBool(key,TRUE);
    // A FreeRDP client always sends its multitransport block; this receiver has no second transport to name.
    setNumber(FreeRDP_MultitransportFlags,0);
    for(auto key:{FreeRDP_ExternalCertificateManagement,FreeRDP_NlaSecurity,FreeRDP_SupportGraphicsPipeline,
                 FreeRDP_GfxH264,FreeRDP_GfxAVC444,FreeRDP_SoftwareGdi})setBool(key,TRUE);
    for(auto key:{FreeRDP_IgnoreCertificate,FreeRDP_AutoAcceptCertificate,FreeRDP_AutoReconnectionEnabled,
                 FreeRDP_TlsSecurity,FreeRDP_RdpSecurity,FreeRDP_ExtSecurity,FreeRDP_GatewayEnabled,
                 FreeRDP_SupportMultitransport,FreeRDP_AudioPlayback,FreeRDP_AudioCapture,FreeRDP_RedirectClipboard,
                 FreeRDP_RedirectDrives,FreeRDP_RedirectPrinters,FreeRDP_RedirectSmartCards,FreeRDP_RemoteApplicationMode})setBool(key,FALSE);
}
RdpSession::~RdpSession(){stop();if(worker_.joinable())worker_.join();}
std::string RdpSession::codecFailure() const {return failure_==Failure::Codec?headset_->failure():std::string();}
void RdpSession::headsetFailed() {
    if(codecFailed_.exchange(true))return;
    std::lock_guard<std::mutex> lock(mutex_);
    if(native_->context)freerdp_abort_connect_context(native_->context);
}
std::string RdpSession::failureName() const {const auto error=error_.load();const char* text=error?freerdp_get_last_error_name(error):nullptr;return text?text:"";}
RdpSession::Failure RdpSession::classify(std::uint32_t error,bool sizeRefused,bool wasConnected) {
    if(sizeRefused)return Failure::Size;
    switch(error) {
        case FREERDP_ERROR_CONNECT_FAILED: case FREERDP_ERROR_DNS_ERROR: case FREERDP_ERROR_DNS_NAME_NOT_FOUND:return Failure::Unreachable;
        case FREERDP_ERROR_TLS_CONNECT_FAILED: case FREERDP_ERROR_SECURITY_NEGO_CONNECT_FAILED:return Failure::Security;
        case FREERDP_ERROR_CONNECT_ACTIVATION_TIMEOUT:return Failure::Timeout;
        case FREERDP_ERROR_CONNECT_TRANSPORT_FAILED:return Failure::Closed;
        default:break;
    }
    // A reason the server sent with its disconnect, or a connected session that ended without one, is the computer's end.
    if(GET_FREERDP_ERROR_CLASS(error)==FREERDP_ERROR_ERRINFO_CLASS || (wasConnected && error==FREERDP_ERROR_SUCCESS))return Failure::Closed;
    return Failure::Other;
}
bool RdpSession::carriesLinkMeasurement() const {
    const auto* s=native_->context->settings;
    return freerdp_settings_get_bool(s,FreeRDP_NetworkAutoDetect) && freerdp_settings_get_bool(s,FreeRDP_SupportHeartbeatPdu) &&
        !freerdp_settings_get_bool(s,FreeRDP_SupportMultitransport) && freerdp_settings_get_uint32(s,FreeRDP_MultitransportFlags)==0;
}
void RdpSession::start() {
    std::lock_guard<std::mutex> lock(mutex_);
    if(worker_.joinable())throw std::runtime_error("RDP session already started");
    if(stopped_ || !grant_->valid()){status_=State::Stopped;return;}
    status_=State::Connecting;worker_=std::thread([this]{run();});
}
void RdpSession::stop() {
    stopped_=true;decoderChoice_->cancel();
    std::lock_guard<std::mutex> lock(mutex_);
    if(native_->context && !freerdp_abort_connect_context(native_->context))status_=State::Failed;
}
bool RdpSession::verifyPeer(const std::string& pem,const std::string& host,unsigned port,unsigned flags) {
    bool valid=false;
    try {
        const auto pin=certificatePin(pem);
        valid=!stopped_ && grant_->valid() && !(flags&(VERIFY_CERT_FLAG_GATEWAY|VERIFY_CERT_FLAG_REDIRECT)) &&
            host==grant_->host_ && port==static_cast<unsigned>(grant_->port_) && pin.size()==grant_->fingerprint_.size() &&
            CRYPTO_memcmp(pin.data(),grant_->fingerprint_.data(),pin.size())==0;
    }catch(const std::exception&){}
    if(!valid)status_=State::CertificateRejected;
    return valid;
}
void RdpSession::run() {
    auto* c=native_->context;auto* f=c->instance;bool eventFailed=false;
    SessionLog::shared().write("desktop connection starting for a panel of "+std::to_string(grant_->width_)+"x"+std::to_string(grant_->height_));
    if(!stopped_ && grant_->valid() && freerdp_connect(f)) {
        status_=State::Connected;
        SessionLog::shared().write("desktop connection established");
        while(!stopped_ && grant_->valid() && !freerdp_shall_disconnect_context(c)) {
            HANDLE handles[64];const DWORD count=freerdp_get_event_handles(c,handles,64);
            if(!count || WaitForMultipleObjects(count,handles,FALSE,200)==WAIT_FAILED || !freerdp_check_event_handles(c)){eventFailed=true;break;}
        }
    }
    decoderChoice_->cancel();
    const auto error=freerdp_get_last_error(c);
    const bool disconnected=freerdp_disconnect(f);
    headset_->close();
    if(pose_){if(!stopped_ && grant_->valid())pose_->connected(false);pose_->stop();}
    if(stopped_ || !grant_->valid())status_=State::Stopped;
    else if(codecFailed_){failure_=Failure::Codec;status_=State::Failed;}
    else if(status_!=State::CertificateRejected) {
        if(error==FREERDP_ERROR_AUTHENTICATION_FAILED)status_=State::Refused;
        else if(eventFailed || !disconnected || error!=FREERDP_ERROR_SUCCESS || status_!=State::Connected) {
            error_=error;failure_=classify(error,sizeRefused_,status_==State::Connected);status_=State::Failed;
        }
        else status_=State::Stopped;
    }
    if(!grant_->password_.empty())OPENSSL_cleanse(grant_->password_.data(),grant_->password_.size());
    const char* errorName=freerdp_get_last_error_name(error);
    SessionLog::shared().write(std::string("desktop connection ended: ")+name(status_.load())+(status_==State::Failed?std::string(", ")+name(failure_.load()):std::string())+
        ", FreeRDP "+(errorName?errorName:"reported no name")+(eventFailed?", its events failed":"")+(disconnected?"":", its disconnect failed"));
}
}
