// SPDX-License-Identifier: GPL-3.0-or-later
// What the test's hands reach of Kit.mm: the person, iOS, the network and the keychain.
#pragma once
#import <Security/Security.h>
#include <string>
#include <vector>
namespace kit {
// Main-queue blocks run in turn(), timers when the test's clock passes them; blocks for another queue run at the next turn.
void turn();
void sleep(double seconds);             // The clock goes on; what was due is run.
double now();
void notify(NSString* name,NSDictionary* info=nil); // NSNotificationCenter; INFO: what the notification carries.
void act(UIBarButtonItem* button);      // The person presses it.
void press(UIView* control);            // A button, a switch, the list pulled down.
UIView* find(UIView* in,Class kind);    // The first subview of that kind.
NSIndexPath* path(int section,int row);
struct Cell { std::string title,text,image;bool busy=false,bar=false,check=false,more=false; }; // MORE: an arrow. TITLE, TEXT: its two lines.
Cell read(UIView* cellOrHeading);
std::string nameOf(UIImage* image);
void hold(UIInterfaceOrientation turned);
std::string str(NSString* s);
NSString* ns(const std::string& s);
// The keychain: the answer to each question. IDENTITY, PIN: errSecSuccess, or the error it gives.
// IDENTITIES: how many it holds. NEXT: the computer's certificate from the PINREADS-th question on.
struct Keychain { OSStatus identity=errSecSuccess,pin=errSecSuccess,group=errSecSuccess;std::string certificate,key,peerId,peerCertificate,next;int reads=0,identities=1,pinReads=0,nextAt=0; };
Keychain& keychain();
// The network: the last browser made, whether it searches, the services it found.
// PROTOCOL: what the services made from now on announce.
struct Network { NSNetServiceBrowser* browser=nil;bool searching=false;int searches=0;std::string protocol="8"; };
Network& network();
NSNetService* service(const std::string& name,const std::string& id,const std::string& peerName,const std::vector<std::string>& addresses);
bool resolving(NSNetService* s); // It was asked for its addresses.
std::string& question();         // What the last alert asked.
void answer(const std::string& button); // The person presses that button of it.
void show(UIViewController* c,UIWindow* window);  // Its view in WINDOW, or in none.
void onTop(UINavigationController* n,UIViewController* c);
void going(UIViewController* c,bool dismissed);
void applicationActive(bool active);
// The phone's sound: its volume, what the app asked iOS for, and Apple's volume control as the app drives it.
// OUTPUT, ID: the audio output in use as iOS names it (empty: none).
// HOLDS: the slider moves nothing (iOS did not take it). WITHOUT: the control has no slider.
struct Sound { float volume=0.5f;std::string category;bool active=false,refusesCategory=false,refusesActive=false,holds=false,without=false;
    int listeners=0,controls=0,strangers=0;double slider=-1;std::vector<unsigned long> events;std::string output="Speaker",id="s"; }; // EVENTS: those sent after each value.
Sound& sound();
id route(const std::string& output,const std::string& id); // What a route notice carries as the route before it.
void volume(double to); // The phone's volume is TO now: a button, another output, or the app's own setting.
}
