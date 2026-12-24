// SPDX-License-Identifier: GPL-3.0-or-later
#include "CatchSettings.hpp"
#include "../ThirdParty/nlohmann/json.hpp"
#include <cmath>
#include <cstdio>
#include <stdexcept>
namespace flatheadset {
namespace {
using Json=nlohmann::json;
[[noreturn]] void refuse(const std::string& what){throw std::invalid_argument(what);}
float number(const Json& object,const char* name,float current,bool positive,double least=0,double most=0) {
    if(!object.contains(name))return current;
    const auto& value=object.at(name);
    if(!value.is_number())refuse(std::string("fit.")+name+" is not a number");
    const double v=value.get<double>();
    if(!std::isfinite(v) || !std::isfinite(static_cast<float>(v)))refuse(std::string("fit.")+name+" is not a finite number");
    if(positive && !(v>0))refuse(std::string("fit.")+name+" must be above zero");
    if(least<most && (v<least || v>most))refuse(std::string("fit.")+name+" must be from "+std::to_string(least).substr(0,5)+" to "+std::to_string(most).substr(0,4));
    return static_cast<float>(v);
}
bool flag(const Json& object,const char* name) {
    if(!object.contains(name))return false;
    if(!object.at(name).is_boolean())refuse(std::string(name)+" is not true or false");
    return object.at(name).get<bool>();
}
}
CatchSettings settingsAtCatch(bool there,const std::optional<std::string>& contents,FHFit builtIn) {
    if(!there){CatchSettings settings;settings.fit=builtIn;return settings;}
    if(!contents)throw std::invalid_argument("the file cannot be read");
    return parseCatchSettings(*contents,builtIn);
}
CatchSettings parseCatchSettings(const std::string& text,FHFit builtIn) {
    Json root;
    try{root=Json::parse(text);}catch(const std::exception& error){refuse(std::string("not JSON: ")+error.what());}
    if(!root.is_object())refuse("the file is not a JSON object");
    for(const auto& item:root.items())
        if(item.key()!="fit" && item.key()!="testPicture" && item.key()!="recordMotion")refuse("unknown member "+item.key());
    CatchSettings settings;settings.fit=builtIn;settings.fromFile=true;
    if(root.contains("fit")) {
        const auto& fit=root.at("fit");
        if(!fit.is_object())refuse("fit is not a JSON object");
        for(const auto& item:fit.items())
            if(item.key()!="k1" && item.key()!="k2" && item.key()!="pictureWidth" && item.key()!="pictureHeight" && item.key()!="picturesApart")refuse("unknown member fit."+item.key());
        settings.fit.k1=number(fit,"k1",settings.fit.k1,false);
        settings.fit.k2=number(fit,"k2",settings.fit.k2,false);
        settings.fit.pictureWidth=number(fit,"pictureWidth",settings.fit.pictureWidth,true);
        settings.fit.pictureHeight=number(fit,"pictureHeight",settings.fit.pictureHeight,true);
        settings.fit.picturesApart=number(fit,"picturesApart",settings.fit.picturesApart,false,-0.25,0.25);
    }
    settings.testPicture=flag(root,"testPicture");
    settings.recordMotion=flag(root,"recordMotion");
    return settings;
}
std::string describeCatch(const CatchSettings& settings,const std::string& viewerProfile,bool fitted) {
    char fit[220];
    std::snprintf(fit,sizeof(fit),"k1 %.6g, k2 %.6g, picture %.6g by %.6g of each eye, %.6g of its width outward",
        settings.fit.k1,settings.fit.k2,settings.fit.pictureWidth,settings.fit.pictureHeight,settings.fit.picturesApart);
    std::string line="Catch: viewer "+viewerProfile+"; fit "+fit+(settings.fromFile?" (hidden Catch settings)":" (built in)");
    if(!fitted)line+=", not applied: this viewer is not the fitted one";
    line+=settings.testPicture?"; test picture on":"; test picture off";
    line+=settings.recordMotion?"; motion recorded":"";
    return line;
}
}
