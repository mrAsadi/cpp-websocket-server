#include "shared_state.hpp"
#include "websocket_session.hpp"

shared_state::
    shared_state(std::string doc_root)
    : doc_root_(std::move(doc_root))
{
}

void shared_state::
    connect(websocket_session *session)
{

    sessions_[session->connection_id] = session;
    send_message(session, "you connected as :" + session->connection_id);
}

void shared_state::
    disconnect(websocket_session *session)
{

    auto const _session = get(session->connection_id);
    if (_session != nullptr)
    {
        sessions_.erase(session->connection_id);
        broadcast("a client disconnected :" + session->connection_id);
    }
}

void shared_state::
    send_message(websocket_session *session, std::string message)
{
    auto const ss = boost::make_shared<std::string const>(std::move(message));
    session->send(ss);
}

void shared_state::
    broadcast(std::string message)
{
    auto const ss = boost::make_shared<std::string const>(std::move(message));
    std::vector<boost::weak_ptr<websocket_session>> v;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        v.reserve(sessions_.size());
        for (const auto &p : sessions_)
            v.emplace_back(p.second->weak_from_this());
    }
    for (auto const &wp : v)
        if (auto sp = wp.lock())
            sp->send(ss);
}

websocket_session *shared_state::
    get(const std::string &connection_id)
{
    auto it = sessions_.find(connection_id);
    return (it != sessions_.end()) ? it->second : nullptr;
}
