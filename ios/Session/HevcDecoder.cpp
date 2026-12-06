// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __APPLE__
#include <VideoToolbox/VideoToolbox.h>
#endif
#include "HevcDecoder.hpp"
#include "PictureFit.hpp"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}
#include <cstring>
namespace flatheadset {
namespace {
std::string averror(int code) {char text[AV_ERROR_MAX_STRING_SIZE]{};av_strerror(code,text,sizeof(text));return text;}
// Only VideoToolbox frames are accepted: when FFmpeg cannot set VideoToolbox up for a stream it offers the
// remaining (software) formats again, and this refuses them, so the access unit fails with a reason.
enum AVPixelFormat videoToolboxOnly(AVCodecContext*,const enum AVPixelFormat* formats) {
    for(auto* f=formats;*f!=AV_PIX_FMT_NONE;++f)if(*f==AV_PIX_FMT_VIDEOTOOLBOX)return *f;
    return AV_PIX_FMT_NONE;
}
class FfmpegHevc final : public HevcDecoder {
public:
    explicit FfmpegHevc(bool hardware):hardware_(hardware){}
    ~FfmpegHevc() override {
        sws_freeContext(scale_);sws_freeContext(eyeScale_);av_frame_free(&frame_);av_frame_free(&transferred_);av_packet_free(&packet_);
        avcodec_free_context(&context_);av_buffer_unref(&device_);
    }
    std::string name() const override {return hardware_?"VideoToolbox":"FFmpeg software HEVC (host tests only)";}
    bool open(std::uint32_t width,std::uint32_t height,std::uint32_t,std::string& reason) override {
        if(context_){reason="the HEVC decoder is already open";return false;}
        const AVCodec* codec=avcodec_find_decoder(AV_CODEC_ID_HEVC);
        if(!codec){reason="this build has no HEVC decoder";return false;}
        if(hardware_) {
#ifdef __APPLE__
            // FFmpeg n8.1 asks VideoToolbox only to enable a hardware HEVC decoder, not to require one
            // (libavcodec/videotoolbox.c, videotoolbox_decoder_config_create), so a phone without one would decode
            // HEVC in software. Apple, VTIsHardwareDecodeSupported(_:): "whether the current system supports
            // hardware decode for the specified codec". No software HEVC under any codec entry.
            if(!VTIsHardwareDecodeSupported(kCMVideoCodecType_HEVC)){reason="this iPhone has no hardware HEVC decoder";return false;}
#endif
            const int created=av_hwdevice_ctx_create(&device_,AV_HWDEVICE_TYPE_VIDEOTOOLBOX,nullptr,nullptr,0);
            if(created<0){reason="VideoToolbox could not start for HEVC ("+averror(created)+")";return false;}
        }
        context_=avcodec_alloc_context3(codec);frame_=av_frame_alloc();transferred_=av_frame_alloc();packet_=av_packet_alloc();
        if(!context_ || !frame_ || !transferred_ || !packet_){reason="no memory for the HEVC decoder";return false;}
        // One picture out for each access unit in: no frame threading, which holds pictures back.
        context_->thread_type=FF_THREAD_SLICE;context_->flags|=AV_CODEC_FLAG_LOW_DELAY;
        context_->width=static_cast<int>(width);context_->height=static_cast<int>(height);
        if(hardware_){context_->hw_device_ctx=av_buffer_ref(device_);context_->get_format=videoToolboxOnly;}
        const int opened=avcodec_open2(context_,codec,nullptr);
        if(opened<0){reason="the HEVC decoder could not open ("+averror(opened)+")";return false;}
        width_=static_cast<int>(width);height_=static_cast<int>(height);outWidth_=width_;outHeight_=height_;
        return true;
    }
    void setOutput(std::uint32_t width,std::uint32_t height) override {outWidth_=static_cast<int>(width);outHeight_=static_cast<int>(height);}
    std::pair<std::uint32_t,std::uint32_t> pictureSize() const override {return {static_cast<std::uint32_t>(width_),static_cast<std::uint32_t>(height_)};}
    bool decode(const std::uint8_t* data,std::size_t size,bool keyFrame,std::vector<std::uint8_t>& bgra,std::string& reason) override {
        if(!context_){reason="the HEVC decoder is not open";return false;}
        if(!data || !size || size>static_cast<std::size_t>(INT32_MAX-AV_INPUT_BUFFER_PADDING_SIZE)){reason="an empty or oversized access unit";return false;}
        // FFmpeg reads past the end of a packet: its padding is zeroed here.
        padded_.assign(data,data+size);padded_.resize(size+AV_INPUT_BUFFER_PADDING_SIZE,0);
        av_packet_unref(packet_);packet_->data=padded_.data();packet_->size=static_cast<int>(size);
        int result=avcodec_send_packet(context_,packet_);
        if(result<0){reason="the HEVC decoder refused an access unit ("+averror(result)+")";return false;}
        av_frame_unref(frame_);
        result=avcodec_receive_frame(context_,frame_);
        if(result==AVERROR(EAGAIN)){reason="the HEVC decoder kept a picture back, so this frame cannot be acknowledged";return false;}
        if(result<0){reason="the HEVC decoder failed ("+averror(result)+")";return false;}
        if(frame_->width!=width_ || frame_->height!=height_){
            // A key frame with new parameter sets: the computer's encoder changed its size. A server before KRdp
            // +stereo3d17 still announces the size it offered; the picture is taken as decoded and fitted to the panel.
            if(!keyFrame || frame_->width<=0 || frame_->height<=0 || frame_->width>16384 || frame_->height>16384){
                reason="the decoder changed the picture size to "+std::to_string(frame_->width)+"x"+std::to_string(frame_->height)+(keyFrame?"":" outside a key frame");return false;
            }
            width_=frame_->width;height_=frame_->height;
        }
        AVFrame* picture=frame_;
        if(hardware_) {
            if(frame_->format!=AV_PIX_FMT_VIDEOTOOLBOX){reason="the picture was not decoded by VideoToolbox";return false;}
            av_frame_unref(transferred_);
            result=av_hwframe_transfer_data(transferred_,frame_,0);
            if(result<0){reason="the VideoToolbox picture could not be read ("+averror(result)+")";return false;}
            av_frame_copy_props(transferred_,frame_);picture=transferred_;
        }
        auto format=static_cast<AVPixelFormat>(picture->format);
        // The stream's own colour description decides the matrix and range (KRdp marks full range). FFmpeg gives a
        // full-range picture as the deprecated "J" formats, with which swscale's cached context never matches and is
        // made again for every frame: they are named by their plain format and an explicit full range.
        int full=picture->color_range==AVCOL_RANGE_JPEG?1:0;
        switch(format){
            case AV_PIX_FMT_YUVJ420P:format=AV_PIX_FMT_YUV420P;full=1;break;
            case AV_PIX_FMT_YUVJ422P:format=AV_PIX_FMT_YUV422P;full=1;break;
            case AV_PIX_FMT_YUVJ444P:format=AV_PIX_FMT_YUV444P;full=1;break;
            default:break;
        }
        const int matrix=picture->colorspace==AVCOL_SPC_BT709?SWS_CS_ITU709:SWS_CS_DEFAULT;
        if(outWidth_!=width_ || outHeight_!=height_)return fitted(picture,format,full,matrix,bgra,reason);
        SwsContext* const previous=scale_;
        scale_=sws_getCachedContext(scale_,width_,height_,format,width_,height_,AV_PIX_FMT_BGRA,SWS_POINT,nullptr,nullptr,nullptr);
        if(!scale_){reason="no colour conversion from "+std::string(av_get_pix_fmt_name(format)?av_get_pix_fmt_name(format):"an unknown format");return false;}
        if(scale_!=previous || matrix!=matrix_ || full!=full_) {
            sws_setColorspaceDetails(scale_,sws_getCoefficients(matrix),full,sws_getCoefficients(SWS_CS_DEFAULT),1,0,1<<16,1<<16);
            matrix_=matrix;full_=full;
        }
        bgra.resize(static_cast<std::size_t>(width_)*height_*4);
        std::uint8_t* planes[4]={bgra.data(),nullptr,nullptr,nullptr};int strides[4]={width_*4,0,0,0};
        if(sws_scale(scale_,picture->data,picture->linesize,0,height_,planes,strides)!=height_){reason="the colour conversion failed";return false;}
        return true;
    }
private:
    // A picture of another size than the panel: each eye scaled once, straight from the decoded planes, into its place.
    bool fitted(AVFrame* picture,AVPixelFormat format,int full,int matrix,std::vector<std::uint8_t>& bgra,std::string& reason) {
        EyeFit fit;
        if(!fitEye(static_cast<std::uint32_t>(width_),static_cast<std::uint32_t>(height_),static_cast<std::uint32_t>(outWidth_),static_cast<std::uint32_t>(outHeight_),fit)){
            reason="a "+std::to_string(width_)+"x"+std::to_string(height_)+" picture cannot be fitted to the panel's two eyes";return false;
        }
        const AVPixFmtDescriptor* desc=av_pix_fmt_desc_get(format);
        if(!desc){reason="an unknown picture format";return false;}
        const int eyeWidth=width_/2;
        SwsContext* const previous=eyeScale_;
        eyeScale_=sws_getCachedContext(eyeScale_,eyeWidth,height_,format,fit.width,fit.height,AV_PIX_FMT_BGRA,SWS_BILINEAR,nullptr,nullptr,nullptr);
        if(!eyeScale_){reason="no colour conversion from "+std::string(desc->name);return false;}
        if(eyeScale_!=previous || matrix!=eyeMatrix_ || full!=eyeFull_) {
            sws_setColorspaceDetails(eyeScale_,sws_getCoefficients(matrix),full,sws_getCoefficients(SWS_CS_DEFAULT),1,0,1<<16,1<<16);
            eyeMatrix_=matrix;eyeFull_=full;
        }
        // Black around the eyes: one row made, then copied (a per-pixel loop cost more than the scaling itself).
        const std::size_t row=static_cast<std::size_t>(outWidth_)*4;
        bgra.resize(row*outHeight_);
        static const std::uint8_t black[4]={0,0,0,255};
        for(std::size_t x=0;x<row;x+=4)std::memcpy(bgra.data()+x,black,4);
        for(int y=1;y<outHeight_;++y)std::memcpy(bgra.data()+row*y,bgra.data(),row);
        for(int eye=0;eye<2;++eye) {
            // The eye's columns in each plane: its first column moved by the plane's own step and chroma shift.
            const std::uint8_t* source[4]={};
            for(int plane=0;plane<4 && picture->data[plane];++plane) {
                int step=0,shift=0;
                for(int c=0;c<desc->nb_components;++c)if(desc->comp[c].plane==plane){step=desc->comp[c].step;shift=(c==1||c==2)?desc->log2_chroma_w:0;break;}
                source[plane]=picture->data[plane]+static_cast<std::ptrdiff_t>((eye*eyeWidth)>>shift)*step;
            }
            std::uint8_t* planes[4]={bgra.data()+(static_cast<std::size_t>(fit.y)*outWidth_+eye*(outWidth_/2)+fit.x)*4,nullptr,nullptr,nullptr};
            int strides[4]={outWidth_*4,0,0,0};
            if(sws_scale(eyeScale_,source,picture->linesize,0,height_,planes,strides)!=fit.height){reason="the colour conversion failed";return false;}
        }
        return true;
    }
    const bool hardware_;
    int width_=0,height_=0,outWidth_=0,outHeight_=0,matrix_=-1,full_=-1,eyeMatrix_=-1,eyeFull_=-1;
    SwsContext* eyeScale_=nullptr;
    AVBufferRef* device_=nullptr;
    AVCodecContext* context_=nullptr;
    AVFrame* frame_=nullptr;
    AVFrame* transferred_=nullptr;
    AVPacket* packet_=nullptr;
    SwsContext* scale_=nullptr;
    std::vector<std::uint8_t> padded_;
};
}
std::unique_ptr<HevcDecoder> makeVideoToolboxHevcDecoder(){return std::make_unique<FfmpegHevc>(true);}
#ifdef FH_HEVC_SOFTWARE_FOR_TESTS
std::unique_ptr<HevcDecoder> makeSoftwareHevcDecoderForTests(){return std::make_unique<FfmpegHevc>(false);}
#endif
}
