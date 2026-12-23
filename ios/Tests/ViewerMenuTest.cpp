// SPDX-License-Identifier: GPL-3.0-or-later
// Sources/ViewerMenu.hpp: what the Viewer sheet lists, and which row is the one in use.
#include "../Sources/ViewerMenu.hpp"
#include <cstdio>
using namespace flatheadset;using K=ViewerRow::Kind;
static int failures=0;
static void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());if(!ok)++failures;}
static custom::Profile kept(const std::string& name,const std::string& phone="iPhone10,5",int w=1920,int h=1080){custom::Profile p{};p.viewer=name;p.phone=phone;p.geometry.panelWidth=w;p.geometry.panelHeight=h;return p;}
static ViewerMenu menu(LensMode mode,const std::string& text={},const std::vector<custom::Profile>& all={}){return viewerMenu(static_cast<int>(mode),text,all,"iPhone10,5",1920,1080);}
static std::string marked(const ViewerMenu& m) {
    std::string all;for(const auto* s:{&m.builtIn,&m.saved,&m.more})for(const auto& r:*s)if(r.chosen)all+=std::to_string(static_cast<int>(r.kind))+r.name+";";
    return all;
}
static std::string of(K k,const std::string& name={}){return std::to_string(static_cast<int>(k))+name+";";}
int main() {
    const auto plain=menu(LensMode::None);
    check(plain.builtIn.size()==4 && plain.builtIn[0].kind==K::Uncorrected && plain.builtIn[1].kind==K::Fitted && plain.builtIn[2].kind==K::CardboardOne && plain.builtIn[3].kind==K::Import,"the four built-in ways, in the menu's order");
    check(plain.saved.size()==1 && plain.saved[0].kind==K::New && plain.more.size()==1 && plain.more[0].kind==K::Pattern,"nothing saved: a new Custom viewer, then the test pattern");
    check(marked(plain)==of(K::Uncorrected) && !plain.fitNote,"uncorrected in use: that row alone");
    check(marked(menu(LensMode::ShineconFitD))==of(K::Fitted) && menu(LensMode::ShineconFitD).fitNote,"the fitted viewer in use: that row alone, with what its fit is");
    check(marked(menu(LensMode::Cardboard))==of(K::CardboardOne),"a Cardboard with no link: the v1 row alone");
    check(marked(menu(LensMode::Cardboard,"google.com/cardboard/cfg?p=x"))==of(K::Import) && !menu(LensMode::Cardboard,"x").fitNote,"with a link: the QR row alone");
    const std::vector<custom::Profile> all={kept("Mine"),kept("Mine"),kept("Hers"),kept("Other phone","iPhone12,1"),kept("Other panel","iPhone10,5",1334,750),kept("Other height","iPhone10,5",1920,1200)};
    const auto listed=menu(LensMode::Custom,"Hers",all);
    check(listed.saved.size()==3 && listed.saved[0].name=="Mine" && listed.saved[1].name=="Hers" && listed.saved[2].kind==K::New,"saved viewers: this phone's and this panel's, one row a name");
    check(marked(listed)==of(K::Saved,"Hers"),"   the one in use alone is marked");
    const auto away=menu(LensMode::Custom,"Other phone",all);
    check(away.saved.size()==4 && marked(away)==of(K::Saved,"Other phone"),"the one in use was made for another phone: listed all the same, and marked");
    check(marked(menu(LensMode::ShineconFitD,"Mine",all))==of(K::Fitted),"a name left from before, with a built-in viewer in use: not marked");
    check(marked(viewerMenu(9,"",all,"iPhone10,5",1920,1080)).empty(),"a stored choice this version does not know: no row is marked");
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"viewer menu: all checks passed");return failures?1:0;
}
