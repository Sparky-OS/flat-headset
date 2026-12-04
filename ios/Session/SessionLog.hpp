// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <mutex>
#include <string>
namespace flatheadset {
// What the receiver did and why a session ended, in one bounded file the person can open. No secret is written here.
class SessionLog {
public:
    static SessionLog& shared();
    // Lines go to PATH from now on. When PATH reaches LIMIT bytes it is kept once as its ".previous" file and a new one starts.
    void open(const std::string& path,std::size_t limit=262144);
    // False when the line could not be kept: no file was opened, or it cannot be written.
    bool write(const std::string& line);
    // True while lines are being kept, so a message may point the person to the file.
    bool kept() const;
    static std::string previous(const std::string& path);
private:
    mutable std::mutex mutex_;
    std::string path_;
    std::size_t limit_=0;
    bool kept_=false;
};
}
