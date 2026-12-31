#include "blynk_notifier.hpp"
#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {
using namespace std::chrono;
constexpr const char *curl = "/usr/bin/curl";
constexpr const char *openssl = "/usr/bin/openssl";
constexpr const char *caBundle = "/etc/ssl/certs/ca-certificates.crt";

enum class Transport { Curl, OpenSSL, Missing };

Transport transport() {
    if (access(curl,X_OK)==0) return Transport::Curl;
    if (access(openssl,X_OK)==0 && access(caBundle,R_OK)==0) return Transport::OpenSSL;
    return Transport::Missing;
}

std::string trim(const std::string &s) {
    auto a=s.find_first_not_of(" \t\r\n");
    return a==s.npos ? "" : s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);
}

bool identifier(const std::string &s) {
    return !s.empty() && s.size()<=128 && s.find_first_not_of(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==s.npos;
}

std::string encode(const std::string &s) {
    const char *hex="0123456789ABCDEF";
    std::string out;
    for (unsigned char c:s) {
        if (std::isalnum(c) || c=='_' || c=='.' || c=='-') out+=c;
        else { out+='%'; out+=hex[c>>4]; out+=hex[c&15]; }
    }
    return out;
}

bool validName(const std::string &s) {
    return s.size()<=128 && std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32 || c==127;});
}

// Only the child stdin carries the URL. Never pass a token in argv, logs or UI errors.
std::string sendEvent(const std::string &host, const std::string &path, int timeout) {
    // Choose once before sending. A failed transfer may already have logged the event.
    const auto backend=transport();
    if (backend==Transport::Missing) return "transport";
    std::string input;
    std::vector<std::string> args;
    if (backend==Transport::Curl) {
        input="url = \"https://"+host+path+"\"\n";
        args={curl,"-q","--silent","--max-time",std::to_string(timeout),"--proto","=https",
            "--max-filesize","8192","--write-out","\n%{http_code}","--config","-"};
    } else {
        // Keep reading the TLS reply after stdin closes. Ask the server to close after one request.
        args={openssl,"s_client","-quiet","-ign_eof","-connect",host+":443","-servername",host,
            "-verify_hostname",host,"-verify_return_error","-CAfile",caBundle};
        input="GET "+path+" HTTP/1.1\r\nHost: "+host+"\r\nConnection: close\r\n\r\n";
    }
    std::vector<char *> argv;
    for (auto &s:args) argv.push_back(s.data());
    argv.push_back(nullptr);
    int fd[2];
    if (socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,fd)) return "transport";
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions)) { close(fd[0]); close(fd[1]); return "transport"; }
    pid_t pid;
    char *env[]={nullptr};
    int failure=posix_spawn_file_actions_adddup2(&actions,fd[1],STDIN_FILENO) ||
        posix_spawn_file_actions_adddup2(&actions,fd[1],STDOUT_FILENO) ||
        posix_spawn_file_actions_addopen(&actions,STDERR_FILENO,"/dev/null",O_WRONLY,0) ||
        posix_spawn(&pid,argv.front(),&actions,nullptr,argv.data(),env);
    posix_spawn_file_actions_destroy(&actions);
    close(fd[1]);
    if (failure) { close(fd[0]); return "transport"; }
    const auto end=steady_clock::now()+seconds(timeout);
    size_t offset=0;
    std::string reply;
    char buf[1024];
    int status=0;
    bool exited=false;
    for (;;) {
        if (steady_clock::now()>=end) {
            if (!exited) {
                kill(pid,SIGKILL);
                while (waitpid(pid,&status,0)<0 && errno==EINTR) {}
            }
            close(fd[0]);
            return "timeout";
        }
        if (!exited && offset<input.size()) {
            auto written=send(fd[0],input.data()+offset,input.size()-offset,MSG_NOSIGNAL|MSG_DONTWAIT);
            if (written>0) {
                offset+=size_t(written);
                if (offset==input.size()) shutdown(fd[0],SHUT_WR);
            }
        }
        auto n=recv(fd[0],buf,sizeof buf,MSG_DONTWAIT);
        if (n>0 && reply.size()<16384) reply.append(buf,size_t(n));
        if (n>0) continue;
        if (n<0 && errno==EINTR) continue;
        if (exited) break;
        // Include process exit in the deadline, even if the child closes stdout early.
        auto result=waitpid(pid,&status,WNOHANG);
        if (result==pid) { exited=true; continue; } // drain any final output
        if (result<0 && errno!=EINTR) { close(fd[0]); return "transport"; }
        std::this_thread::sleep_for(milliseconds(20));
    }
    close(fd[0]);
    if (!WIFEXITED(status)) return "network";
    const int rc=WEXITSTATUS(status);
    std::string code;
    if (backend==Transport::Curl) {
        if (rc==28) return "timeout";
        // Only retry failures known to precede delivery.
        if (rc==6 || rc==7) return "offline";
        if (rc!=0) return "network";
        auto pos=reply.rfind('\n');
        if (pos==reply.npos) return "network";
        code=reply.substr(pos+1);
    } else {
        if (rc!=0 || offset!=input.size() || reply.find("\r\n\r\n")==reply.npos) return "network";
        std::istringstream line(reply.substr(0,reply.find("\r\n")));
        std::string version;
        line>>version>>code;
        if (version!="HTTP/1.1" && version!="HTTP/1.0") return "network";
    }
    if (code=="200" || code=="204") return "accepted";
    if (code=="429") return "limited";
    if (code=="401" || reply.find("Invalid token")!=reply.npos) return "token";
    if (code=="400" && reply.find("Event")!=reply.npos) return "event";
    if (code.size()==3 && code[0]=='3') return "region";
    return "rejected";
}
} // namespace

void BlynkNotifier::start(const std::string &path, Lookup lookup) {
    lookup_=std::move(lookup);
    const auto directory=path.substr(0,path.find_last_of('/')+1);
    path_=directory+".blynk_aliases";
    language_path_=directory+".blynk_language";
    std::ifstream saved(language_path_);
    std::string preference;
    if (saved>>preference && preference=="en") language_="en";
    std::ifstream in(path);
    std::string line;
    while (std::getline(in,line)) {
        line=trim(line);
        if (line.empty() || line[0]=='#') continue;
        auto eq=line.find('=');
        if (eq==line.npos) {
            if (line.size()==32 && identifier(line)) token_=line;
            continue;
        }
        auto key=trim(line.substr(0,eq)), v=trim(line.substr(eq+1));
        if (v.size()>=2 && (v.front()=='"' || v.front()=='\'') && v.front()==v.back())
            v=v.substr(1,v.size()-2);
        if (key=="BLYNK_AUTH_TOKEN") token_=v;
        else if (key=="BLYNK_ENABLED") enabled_=v=="true" || v=="1";
        else if (key=="BLYNK_EVENT_CODE") alarm_code_=v;
        else if (key=="BLYNK_TEST_EVENT_CODE") test_code_=v;
        else if (key=="BLYNK_TIMEOUT_SEC" && v.size()==1 && v[0]>='1' && v[0]<='5') timeout_=v[0]-'0';
        else if (key=="BLYNK_SERVER") {
            host_=v.rfind("https://",0)==0 ? v.substr(8) : "";
            if (host_!="blynk.cloud" && (host_.size()<=12 || host_.substr(host_.size()-12)!=".blynk.cloud" ||
                !identifier(host_.substr(0,host_.size()-12)))) error_="config";
        }
    }
    if (token_.empty()) error_="missing";
    else if (!identifier(token_) || !identifier(alarm_code_) || !identifier(test_code_) ||
             alarm_code_==test_code_) error_="config";
    else if (transport()==Transport::Missing) error_="transport";
    std::ifstream aliases(path_);
    while (std::getline(aliases,line) && aliases_.size()<256)
        if (line.size()>18 && line[17]=='\t' && validName(line.substr(18)))
            aliases_[line.substr(0,17)]=line.substr(18);
    if (error_.empty()) worker_=std::thread(&BlynkNotifier::run,this);
}

BlynkNotifier::~BlynkNotifier() {
    { std::lock_guard<std::mutex> lock(mutex_); stopping_=true; }
    cv_.notify_one();
    if (worker_.joinable()) worker_.join();
}

bool BlynkNotifier::setAlias(const std::string &mac, const std::string &raw, bool initial) {
    if (!validName(raw)) return false;
    auto name=trim(raw);
    std::lock_guard<std::mutex> serial(file_mutex_);
    Names copy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it=aliases_.find(mac);
        if (it!=aliases_.end() && (initial || it->second==name)) return true;
        if (it==aliases_.end() && name.empty()) return true;
        copy=aliases_;
    }
    if (name.empty()) copy.erase(mac); else copy[mac]=name;
    if (copy.size()>256) return false;
    std::string tmp=path_+".tmp";
    std::ofstream file(tmp);
    for (auto &entry:copy) file<<entry.first<<'\t'<<entry.second<<'\n';
    file.close();
    if (!file || std::rename(tmp.c_str(),path_.c_str())) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    aliases_.swap(copy);
    return true;
}

bool BlynkNotifier::setLanguage(const std::string &language) {
    if (language!="vi" && language!="en") return false;
    std::lock_guard<std::mutex> serial(file_mutex_);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (language_==language) return true;
    }
    // Keep flash writes outside the lock used by detector callbacks.
    const auto tmp=language_path_+".tmp";
    std::ofstream file(tmp);
    file<<language<<'\n';
    file.close();
    if (!file || std::rename(tmp.c_str(),language_path_.c_str())) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    language_=language;
    return true;
}

void BlynkNotifier::enable(bool value) {
    std::lock_guard<std::mutex> lock(mutex_);
    enabled_=value;
    if (!value) queue_.erase(std::remove_if(queue_.begin(),queue_.end(),
        [](const Job &j){return j.id!=0;}),queue_.end());
    cv_.notify_one();
}

bool BlynkNotifier::test(const std::string &mac, const std::string &language) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto now=Clock::now();
    if (!error_.empty() || now<next_test_ || busy_ || !queue_.empty()) return false;
    next_test_=now+seconds(5);
    queue_.push_back({0,now,{mac},(language.empty()?language_:language)=="en",std::time(nullptr)});
    cv_.notify_one();
    return true;
}

void BlynkNotifier::alarm(uint64_t id, bool first, const std::string &mac, std::time_t occurred) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!enabled_ || !error_.empty()) return;
    if (!first) {
        for (auto &j:queue_) if (j.id==id) {
            if (std::find(j.devices.begin(),j.devices.end(),mac)==j.devices.end()) j.devices.push_back(mac);
            j.timestamp=std::min(j.timestamp,occurred);
        }
        return;
    }
    if (queue_.size()>=16) { result_="overflow"; return; }
    queue_.push_back({id,Clock::now()+seconds(1),{mac},language_=="en",occurred});
    cv_.notify_one();
}

std::string BlynkNotifier::status() {
    std::lock_guard<std::mutex> lock(mutex_);
    auto ms=duration_cast<milliseconds>(next_test_-Clock::now()).count();
    std::ostringstream out;
    out<<std::boolalpha<<"{\"enabled\":"<<enabled_<<",\"error\":\""<<error_
       <<"\",\"language\":\""<<language_<<"\",\"busy\":"<<(busy_ || !queue_.empty())<<",\"wait_ms\":"<<std::max<int64_t>(0,ms)
       <<",\"last\":"<<sent_<<",\"kind\":\""<<kind_<<"\",\"result\":\""<<result_<<"\"}";
    return out.str();
}

void BlynkNotifier::run() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (!stopping_) {
        if (queue_.empty()) { cv_.wait(lock); continue; }
        const auto due=queue_.front().due;
        if (Clock::now()<due) { cv_.wait_until(lock,due); continue; }
        auto job=std::move(queue_.front());
        queue_.pop_front();
        busy_=true;
        auto names=aliases_;
        lock.unlock();
        auto result=deliver(job,std::move(names));
        lock.lock();
        busy_=false;
        result_=result;
        kind_=job.id ? "alarm" : "test";
        sent_=std::time(nullptr);
    }
}

std::string BlynkNotifier::deliver(const Job &job, Names names) {
    for (const auto &mac:job.devices) if (!mac.empty() && !names.count(mac)) {
        auto clients=lookup_();
        names.insert(clients.begin(),clients.end());
        break;
    }
    std::ostringstream msg;
    const bool en=job.english;
    if (job.id) msg<<(en ? "FALL DETECTED" : u8"CẢNH BÁO PHÁT HIỆN NGÃ");
    else msg<<(en ? "TEST NOTIFICATION" : u8"THÔNG BÁO THỬ NGHIỆM");
    msg<<'\n'<<(en ? (job.devices.size()>1 ? "Devices: " : "Device: ") : u8"Thiết bị: ");
    bool first=true;
    for (auto &mac:job.devices) {
        if (!first) msg<<", ";
        first=false;
        if (names.count(mac)) msg<<names.at(mac);
        else if (mac.size()==17) msg<<"TX-"<<mac.substr(9);
        else msg<<(en ? "CSI router" : "Router CSI");
    }
    std::tm local{};
    // Asia/Ho_Chi_Minh is UTC+7. Do not change the process timezone or depend on router tzdata.
    const std::time_t vietnamTime=job.timestamp+7*60*60;
    if (!gmtime_r(&vietnamTime,&local)) return "config";
    msg<<'\n'<<(en ? "Time: " : u8"Thời gian: ")
       <<std::put_time(&local,"%H:%M:%S")<<u8" – "<<std::put_time(&local,"%d/%m/%Y");
    if (job.id) msg<<(en ? "\nPlease check immediately!" : u8"\nVui lòng kiểm tra ngay!");
    auto path="/external/api/logEvent?token="+token_+"&code="+(job.id?alarm_code_:test_code_)+
              "&description="+encode(msg.str());
    for (int attempt=0; ; ++attempt) {
        auto result=sendEvent(host_,path,timeout_);
        if (result!="offline") return result;
        if (!job.id || attempt==2) return "network";
        std::unique_lock<std::mutex> lock(mutex_);
        if (cv_.wait_for(lock,seconds(1),[this]{return stopping_ || !enabled_;})) return "network";
    }
}
