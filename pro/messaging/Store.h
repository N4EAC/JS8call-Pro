// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine/MessageEngine.h"
#include <memory>
#include <optional>
#include <map>
namespace js8pro {
struct InboxItem {
    std::int64_t id=0,utcMs=0,dialHz=0;
    std::string type="UNREAD",from,to,text,path,grid,command;
    int snr=0,offsetHz=1500;
    Speed speed=Speed::Normal;
    float driftSeconds=0;
};
bool matchesInboxCall(const InboxItem&,const std::string&);
// Normalize paragraph boundaries without changing significant on-air spacing.
std::string wireText(std::string);
struct SavedMessage { std::int64_t id=0; std::string title,text; };
struct Contact {std::string call,name,comments;};
using AdifFields=std::map<std::string,std::string>;
AdifFields parseAdditionalFields(const std::string&);
void validateAdditionalFields(const AdifFields&);
struct QsoEntry {
    std::int64_t id=0,onMs=0,offMs=0,frequencyHz=0;
    std::string call,grid,sent,received,name,comments,stationCall,stationGrid,operatorCall;
    AdifFields additional;
};
class MessageStore {
public:
    explicit MessageStore(const std::string& directory="");
    ~MessageStore();
    std::int64_t put(const InboxItem&,const std::string& receiveKey={});
    int unreadCount() const;
    std::uint64_t inboxRevision() const;
    std::uint64_t metadataRevision() const;
    std::vector<InboxItem> inbox(const std::string& type="") const;
    std::optional<InboxItem> message(std::int64_t) const;
    void setType(std::int64_t,const std::string&);
    void erase(std::int64_t);
    std::optional<InboxItem> nextFor(const std::string& callsign,const std::string& group,std::int64_t nowMs) const;
    void delivered(std::int64_t,const std::string& recipient);
    std::vector<SavedMessage> saved() const;
    std::int64_t save(const SavedMessage&);
    void eraseSaved(std::int64_t);
    void state(const std::string& key,const std::string& value);
    std::string state(const std::string& key) const;
    void eraseContact(const std::string&);
    int importQsos(const std::vector<QsoEntry>&);
    std::int64_t logQso(const QsoEntry&);
    std::int64_t lastQsoId() const;
    std::vector<QsoEntry> qsos(std::int64_t after=0) const;
    void contact(const Contact&);
    std::vector<Contact> contacts() const;
    std::string messageJson(std::int64_t) const;
    void exportLogs();
    void clearLog(bool qsos);
    void logReceiveFrame(const JS8::Event::Decoded&,const std::string& formatted,std::int64_t observedMs,std::int64_t dialHz,int driftMs=0,bool enabled=true);
    void logDirected(const DirectedLog&,std::int64_t utcMs,std::int64_t dialHz,int selectedOffset,const std::string& eot);
    void logTransmit(const std::string&,std::int64_t utcMs,std::int64_t dialHz,bool completed);
    const std::string& directory() const;
    static std::string adif(const QsoEntry&);
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
std::string utcText(std::int64_t);
std::optional<std::int64_t> parseUtc(const std::string&);
std::string baseCall(std::string);
std::string oneLine(std::string);
std::string ageText(std::int64_t nowMs,std::int64_t thenMs);
}
