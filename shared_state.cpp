#include "shared_state.hpp"
#include "websocket_session.hpp"

shared_state::
    shared_state(std::string doc_root)
    : doc_root_(std::move(doc_root))
{
}

void shared_state::
    connect(const std::string &connection_id, const std::string &user_id, const std::string &platform, websocket_session *session)
{
    std::lock_guard<std::mutex> lock(mutex_);
    sessions_[connection_id] = session;
    userConnections_[connection_id] = user_id;
    json::object private_message{
        {"event", "connected"},
        {"platform", platform},
        {"userId", user_id},
        {"connectionId", connection_id},
        {"message", "you connected successfully!"},
    };

    send(connection_id, json::serialize(private_message).c_str());
    json::object broadcast_connected_message{
        {"event", "connected"},
        {"userId", user_id},
        {"message", "client connected successfully!"},
    };
    broadcast(json::serialize(broadcast_connected_message).c_str());
}

void shared_state::
    disconnect(const std::string &connection_id, const std::string &user_id, const std::string &platform)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (connection_id != "")
    {
        auto it = sessions_.find(connection_id);
        auto uit = userConnections_.find(connection_id);

        if (it != sessions_.end())
        {
            sessions_.erase(it);
        }
        else
        {
            std::cerr << "Disconnect: Connection not found - " << connection_id << "\n";
        }

        if (uit != userConnections_.end())
            userConnections_.erase(uit);

        json::object message{
            {"platform", platform},
            {"event", "disconnect"},
            {"userId", user_id},
            {"connectionId", connection_id},
            {"message", "client disconnected successfully!"},
        };
        broadcast(json::serialize(message).c_str());
    }
}

void shared_state::
    send(const std::string &connection_id, const std::string &message)
{
    auto const session = get(connection_id);
    if (session != nullptr)
    {
        auto const ss = boost::make_shared<std::string const>(std::move(message));
        session->send(ss);
    }
}

void shared_state::
    broadcast(const std::string &message)
{
    for (const auto &entry : sessions_)
    {
        websocket_session *session = entry.second;
        if (session != nullptr)
        {
            send(session->connection_id, message);
        }
    }
}

websocket_session *shared_state::
    get(const std::string &connection_id)
{
    auto it = sessions_.find(connection_id);
    return (it != sessions_.end()) ? it->second : nullptr;
}

void shared_state::joinGroup(const std::string &connection_id, const std::string &group_name)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = userConnections_.find(connection_id);
    if (it != userConnections_.end())
    {
        const std::string &user_id = it->second;
        if (hasJoinPermission(connection_id, group_name))
        {
            groups_[group_name].push_back(connection_id);
            connectionToGroup_[connection_id] = group_name;
            json::object group_left{
                {"event", "joinGroup"},
                {"group", group_name},
                {"userId", user_id},
                {"message", "you joined to the group successfully!"},
            };
            send(connection_id, json::serialize(group_left).c_str());
        }
        else
        {
            json::object fail_to_join{
                {"event", "groupMessage"},
                {"group", group_name},
                {"userId", user_id},
                {"message", "You have not enough permission for join to this group."},
            };
            send(connection_id, json::serialize(fail_to_join).c_str());
        }
    }
}

void shared_state::leaveGroup(const std::string &connection_id, const std::string &group_name)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = connectionToGroup_.find(connection_id);
    auto uit = userConnections_.find(connection_id);
    if (uit != userConnections_.end())
    {
        const std::string &user_id = uit->second;

        if (it != connectionToGroup_.end() && it->second == group_name)
        {
            groups_[group_name].erase(std::remove(groups_[group_name].begin(), groups_[group_name].end(), connection_id), groups_[group_name].end());
            connectionToGroup_.erase(it);
            json::object group_left{
                {"event", "leftGroup"},
                {"group", group_name},
                {"userId", user_id},
                {"message", "you left the group successfully!"},
            };
            send(connection_id, json::serialize(group_left).c_str());
        }
    }
}

void shared_state::sendToGroup(const std::string &group_name, const std::string &sender_connection_id, const std::string &message)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = userConnections_.find(sender_connection_id);
    if (it != userConnections_.end())
    {
        const std::string &user_id = it->second;
        if (hasSendPermission(sender_connection_id, group_name))
        {
            auto members = getGroupMembers(group_name);
            for (const auto &member : members)
            {
                if (member != sender_connection_id)
                {
                    json::object message_to_send{
                        {"event", "groupMessage"},
                        {"group", group_name},
                        {"userId", user_id},
                        {"message", message},
                    };
                    send(member, json::serialize(message_to_send).c_str());
                }
            }
        }
        else
        {
            json::object fail_to_send{
                {"event", "groupMessage"},
                {"group", group_name},
                {"userId", user_id},
                {"message", "You have not enough permission for sending to this group."},
            };
            send(sender_connection_id, json::serialize(fail_to_send).c_str());
        }
    }
}

void shared_state::sendToConnection(const std::string &sender_connection_id, const std::string &receiver_connection_id, const std::string &message)
{
    auto receiver_session = get(receiver_connection_id);
    if (receiver_session != nullptr)
    {
        send(receiver_session->connection_id, message);
    }
}

std::vector<std::string> shared_state::getGroupMembers(const std::string &group_name)
{
    auto it = groups_.find(group_name);
    return (it != groups_.end()) ? it->second : std::vector<std::string>();
}

std::string shared_state::grantJoinPermissions(const std::string &connection_id, const std::vector<std::string> &permissions)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = sessions_.find(connection_id);
    if (it == sessions_.end())
    {
        return "Join Connection not found for :" + connection_id;
    }
    joinPermissions_[connection_id] = permissions;
    return "Join permission granted";
}

void shared_state::revokeJoinPermissions(const std::string &connection_id, const std::vector<std::string> &permissions)
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &permission : permissions)
    {
        auto &connectionPermissions = joinPermissions_[connection_id];
        auto it = std::find(connectionPermissions.begin(), connectionPermissions.end(), permission);
        if (it != connectionPermissions.end())
        {
            connectionPermissions.erase(it);
        }
    }
}

bool shared_state::hasJoinPermission(const std::string &connection_id, const std::string &permission)
{
    auto it = joinPermissions_.find(connection_id);
    if (it != joinPermissions_.end())
    {
        const std::vector<std::string> &permissions = it->second;
        return std::find(permissions.begin(), permissions.end(), permission) != permissions.end();
    }
    return false;
}

std::string shared_state::grantSendPermissions(const std::string &connection_id, const std::vector<std::string> &permissions)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = sessions_.find(connection_id);
    if (it == sessions_.end())
    {
        return "Send Connection not found for :" + connection_id;
    }
    sendPermissions_[connection_id] = permissions;
    return "Send permission granted";
}

void shared_state::revokeSendPermissions(const std::string &connection_id, const std::vector<std::string> &permissions)
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &permission : permissions)
    {
        auto &connectionPermissions = sendPermissions_[connection_id];
        auto it = std::find(connectionPermissions.begin(), connectionPermissions.end(), permission);
        if (it != connectionPermissions.end())
        {
            connectionPermissions.erase(it);
        }
    }
}

bool shared_state::hasSendPermission(const std::string &connection_id, const std::string &permission)
{
    auto it = sendPermissions_.find(connection_id);
    if (it != sendPermissions_.end())
    {
        const std::vector<std::string> &permissions = it->second;
        return std::find(permissions.begin(), permissions.end(), permission) != permissions.end();
    }
    return false;
}