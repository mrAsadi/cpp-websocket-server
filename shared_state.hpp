#ifndef IR_WEBSOCKET_SHARED
#define IR_WEBSOCKET_SHARED

#pragma once

#include <boost/smart_ptr.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <mutex>


class websocket_session;

class shared_state
{
    std::string doc_root_;
    std::mutex mutex_;
    std::unordered_map<std::string, websocket_session *> sessions_;

public:
    explicit shared_state(std::string doc_root);

    std::string const &
    doc_root() const noexcept
    {
        return doc_root_;
    }

    void connect(websocket_session* session);
    void disconnect(websocket_session* session);
    void send_message(websocket_session* session,std::string message);
    void broadcast(std::string message);
    websocket_session* get(const std::string &connection_id);
};

#endif
