// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio/Notification.h"
#include <sndfile.h>
#include <portaudio.h>
#include "audio/Runtime.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <stdexcept>
#include <algorithm>
namespace js8pro {
NotificationPcm notificationPcm(const std::string& path,int channels,int selected){
    if(channels<1||channels>2||selected<0||selected>2||(channels==1&&selected!=0))throw std::runtime_error("Notification channel is unavailable.");
    SF_INFO info{};auto* file=sf_open(path.c_str(),SFM_READ,&info);if(!file)throw std::runtime_error("Cannot read notification audio.");
    if(info.channels<1||info.channels>8||info.samplerate<8000||info.samplerate>192000||info.frames<1||info.frames>info.samplerate*60LL){sf_close(file);throw std::runtime_error("Notification audio must be at most 60 seconds at 8–192 kHz.");}
    std::vector<float> input(info.frames*info.channels);const auto n=sf_readf_float(file,input.data(),info.frames);sf_close(file);if(n!=info.frames)throw std::runtime_error("Incomplete notification audio.");
    NotificationPcm out{info.samplerate,channels,std::vector<float>(info.frames*channels,0)};
    for(sf_count_t i=0;i<info.frames;++i){float mono=0;for(int c=0;c<info.channels;++c)mono+=input[i*info.channels+c]/info.channels;mono=std::clamp(mono,-1.0f,1.0f);for(int c=0;c<channels;++c)if(selected==2||c==selected)out.samples[i*channels+c]=mono;}
    return out;
}
class NotificationPlayer::Impl {
public:
    struct Job{std::string path,device;int channel;};std::mutex mutex;std::condition_variable_any wake;std::deque<Job> jobs;std::string failure;std::jthread worker;
    Impl():worker([this](std::stop_token stop){while(!stop.stop_requested()){Job job;{std::unique_lock lock(mutex);wake.wait(lock,stop,[&]{return !jobs.empty();});if(stop.stop_requested())break;job=std::move(jobs.front());jobs.pop_front();}PaStream* stream=nullptr;bool initialized=false;try{
        auto check=[](PaError e){if(e<0)throw std::runtime_error(Pa_GetErrorText(e));};check(acquirePortAudio());initialized=true;int id=Pa_GetDefaultOutputDevice();if(!job.device.empty()){id=paNoDevice;for(int i=0;i<Pa_GetDeviceCount();++i){const auto* d=Pa_GetDeviceInfo(i);const auto* h=Pa_GetHostApiInfo(d->hostApi);if(std::string(h->name)+" · "+d->name==job.device&&d->maxOutputChannels)id=i;}}
        const auto* device=Pa_GetDeviceInfo(id);if(!device||device->maxOutputChannels<(job.channel==0?1:2))throw std::runtime_error("Notification output device/channel is unavailable.");const int channels=std::min(device->maxOutputChannels,2);const auto pcm=notificationPcm(job.path,channels,job.channel);PaStreamParameters output{};output.device=id;output.channelCount=channels;output.sampleFormat=paFloat32;output.suggestedLatency=device->defaultLowOutputLatency;check(Pa_IsFormatSupported(nullptr,&output,pcm.rate));check(Pa_OpenStream(&stream,nullptr,&output,pcm.rate,256,paNoFlag,nullptr,nullptr));check(Pa_StartStream(stream));for(std::size_t i=0;i<pcm.samples.size()&&!stop.stop_requested();){const auto count=std::min<std::size_t>(256,(pcm.samples.size()-i)/channels);check(Pa_WriteStream(stream,pcm.samples.data()+i,count));i+=count*channels;}if(stop.stop_requested())Pa_AbortStream(stream);else check(Pa_StopStream(stream));
    }catch(const std::exception& e){std::lock_guard lock(mutex);failure=e.what();}if(stream)Pa_CloseStream(stream);if(initialized)releasePortAudio();}}){}
    ~Impl(){worker.request_stop();wake.notify_all();}
};
NotificationPlayer::NotificationPlayer():impl_(std::make_unique<Impl>()){}NotificationPlayer::~NotificationPlayer()=default;
void NotificationPlayer::play(std::string path,std::string device,int channel){std::lock_guard lock(impl_->mutex);if(impl_->jobs.size()>=8)impl_->jobs.pop_front();impl_->jobs.push_back({std::move(path),std::move(device),channel});impl_->wake.notify_all();}
std::string NotificationPlayer::error(){std::lock_guard lock(impl_->mutex);auto out=std::move(impl_->failure);impl_->failure.clear();return out;}
}
