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
void notify(NSString* name);            // NSNotificationCenter.
void act(UIBarButtonItem* button);      // The person presses it.
std::string str(NSString* s);
NSString* ns(const std::string& s);
// The keychain: the answer to each question. IDENTITY, PIN: errSecSuccess, or the error it gives.
struct Keychain { OSStatus identity=errSecSuccess,pin=errSecSuccess;std::string certificate,key,peerId,peerCertificate;int reads=0; };
Keychain& keychain();
// The network: the last browser made, whether it searches, the services it found.
struct Network { NSNetServiceBrowser* browser=nil;bool searching=false;int searches=0; };
Network& network();
NSNetService* service(const std::string& name,const std::string& id,const std::string& peerName,const std::vector<std::string>& addresses);
void show(UIViewController* c,UIWindow* window);  // Its view in WINDOW, or in none.
void onTop(UINavigationController* n,UIViewController* c);
void going(UIViewController* c,bool dismissed);
void applicationActive(bool active);
}
