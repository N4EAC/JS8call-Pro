// SPDX-License-Identifier: GPL-3.0-or-later
#include "Server.h"
#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <boost/beast/websocket.hpp>
#include <chrono>
#include <deque>
#include <mutex>
#include <thread>

namespace aether_test {
namespace asio=boost::asio;namespace beast=boost::beast;
using tcp=asio::ip::tcp;
class Server::Impl {
public:
    asio::io_context io;
    tcp::acceptor acceptor{io,{asio::ip::address_v4::loopback(),0}};
    beast::websocket::stream<tcp::socket> ws{io};
    beast::flat_buffer input;
    asio::steady_timer timer{io};
    struct Message{bool binary;std::vector<std::uint8_t> bytes;};
    std::deque<Message> output;
    mutable std::mutex mutex;
    Snapshot result;
    bool audio=false,keyed=false;
    std::int64_t dial=14078000,txDial=14078000;
    std::string mode="DIGU",fragment;
    std::chrono::steady_clock::time_point nextPoll{},nextAudio{};
    std::jthread thread;
    Impl() {
        acceptor.async_accept(ws.next_layer(),[this](auto ec){
            if(ec)return;
            ws.async_accept([this](auto ec){
                if(ec)return;
                text("device:AetherSDR;protocol:ExpertSDR3,2.1;vfo:0,0,14078000;vfo:0,1,14078000;modulation:0,DIGU;split_enable:0,false;trx:0,false;ready;");
                read();nextPoll=std::chrono::steady_clock::now();poll();
            });
        });
        thread=std::jthread([this]{io.run();});
    }
    ~Impl(){io.stop();if(thread.joinable())thread.join();}
    void send(bool binary,std::vector<std::uint8_t> bytes){
        output.push_back({binary,std::move(bytes)});if(output.size()==1)write();
    }
    void text(const std::string& value){send(false,{value.begin(),value.end()});}
    void write(){
        ws.binary(output.front().binary);
        ws.async_write(asio::buffer(output.front().bytes),[this](auto ec,std::size_t){
            if(ec)return;output.pop_front();if(!output.empty())write();
        });
    }
    void read(){
        ws.async_read(input,[this](auto ec,std::size_t){
            if(ec)return;
            try{
                if(ws.got_text())commands(beast::buffers_to_string(input.data()));
                else{
                    std::vector<std::uint8_t> bytes(input.size());asio::buffer_copy(asio::buffer(bytes),input.data());
                    std::lock_guard lock(mutex);
                    // Closed-context frames are ignored by the reference server.
                    if(keyed){result.playback.accept(bytes);++result.replies;}
                }
            }catch(const std::exception& e){std::lock_guard lock(mutex);result.error=e.what();return;}
            input.consume(input.size());read();
        });
    }
    void commands(const std::string& value){
        fragment+=value;
        while(fragment.find(';')!=std::string::npos){
            const auto end=fragment.find(';');const auto command=fragment.substr(0,end);fragment.erase(0,end+1);
            if(command.starts_with("audio_start:")){audio=true;nextAudio=std::chrono::steady_clock::now();text(command+";");}
            else if(command.starts_with("audio_stop:")){audio=false;text(command+";");}
            else if(command.starts_with("trx:0,")){
                keyed=command.find("true")!=std::string::npos;
                {std::lock_guard lock(mutex);result.keyed=keyed;}
                text(keyed?"trx:0,true;":"trx:0,false;");
                nextAudio=std::chrono::steady_clock::now();
                if(keyed)clock();
            }else if(command.starts_with("vfo:0,0,")){dial=std::stoll(command.substr(8));text(command+";");}
            else if(command.starts_with("vfo:0,1,")){txDial=std::stoll(command.substr(8));text(command+";");}
            else if(command.starts_with("modulation:0,")){mode=command.substr(13);text(command+";");}
            else if(command.starts_with("split_enable:"))text(command+";");
            // RX negotiates mono/float/512. Like the reference implementation,
            // TX retains a 2048-scalar, two-channel 48k clock independently.
        }
    }
    void clock(){
        if(!audio)return;
        if(keyed){
            std::vector<std::uint8_t> header(64,0);
            word(header,1,48000);word(header,2,3);word(header,5,2048);word(header,6,3);word(header,7,2);
            {std::lock_guard lock(mutex);word(header,8,++result.requests);}
            send(true,std::move(header));
            nextAudio+=std::chrono::nanoseconds(1024LL*1000000000/48000);
        }else{
            std::vector<std::uint8_t> rx(64+512*4,0);
            word(rx,1,48000);word(rx,2,3);word(rx,5,512);word(rx,6,1);word(rx,7,1);
            send(true,std::move(rx));nextAudio+=std::chrono::nanoseconds(512LL*1000000000/48000);
        }
    }
    void poll(){
        nextPoll+=std::chrono::milliseconds(5);timer.expires_at(nextPoll);
        timer.async_wait([this](auto ec){
            if(ec)return;
            const auto now=std::chrono::steady_clock::now();
            // A delayed callback retains the sample budget; no slow 25ms clock.
            unsigned budget=0;while(audio&&now>=nextAudio&&budget++<16)clock();
            poll();
        });
    }
};
Server::Server():impl_(std::make_unique<Impl>()){}
Server::~Server()=default;
std::string Server::endpoint()const{return "ws://127.0.0.1:"+std::to_string(impl_->acceptor.local_endpoint().port());}
Snapshot Server::snapshot()const{std::lock_guard lock(impl_->mutex);return impl_->result;}
}
