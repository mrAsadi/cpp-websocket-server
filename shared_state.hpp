#ifndef IR_WEBSOCKET_SHARED
#define IR_WEBSOCKET_SHARED

#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <mutex>


class websocket_session;

class shared_state
{
    std::string doc_root_;
    std::unordered_map<std::string, websocket_session *> sessions_;

public:
    explicit shared_state(std::string doc_root);

    std::string const &
    doc_root() const noexcept
    {
        return doc_root_;
    }

    void connect(const std::string &connection_id,websocket_session* session);
    void disconnect(const std::string &connection_id);
    void send(const std::string &connection_id,const std::string &message);
    void broadcast(const std::string &message);
    websocket_session* get(const std::string &connection_id);
};

#endif
