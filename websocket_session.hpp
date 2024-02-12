#ifndef IR_WEBSOCKET_SHARED_STATE
#define IR_WEBSOCKET_SHARED_STATE

#pragma once
#include "include/jwt-cpp/traits/boost-json/defaults.h"
#include "base.hpp"
#include "shared_state.hpp"
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <queue>

class shared_state;

class websocket_session : public std::enable_shared_from_this<websocket_session>
{
    websocket::stream<beast::ssl_stream<beast::tcp_stream>> ws_;
    beast::flat_buffer buffer_;
    std::vector<std::shared_ptr<std::string const>> queue_;
    std::string connection_id;
    std::shared_ptr<shared_state> state_;

    void
    fail(beast::error_code ec, char const *what)
    {
        if (ec == net::ssl::error::stream_truncated)
            return;

        if (ec == net::error::operation_aborted || ec == websocket::error::closed)
            return;

        std::cerr << what << "  | websocket_session | : " << ec.message() << "\n";
    }

public:
    // Take ownership of the socket
    websocket_session(beast::ssl_stream<beast::tcp_stream> &&stream, std::shared_ptr<shared_state> state)
        : ws_(std::move(stream)), state_(std::move(state))
    {
    }

    ~websocket_session()
    {
        // Remove this session from the list of active sessions
        state_->disconnect(connection_id);
    }

    std::string generate_random_string(int length)
    {
        const char charset[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
        const int charset_size = sizeof(charset) - 1;
        std::mt19937_64 rng(std::time(nullptr));
        std::uniform_int_distribution<int> distribution(0, charset_size - 1);

        std::string random_string;
        random_string.reserve(length);

        for (int i = 0; i < length; ++i)
        {
            random_string.push_back(charset[distribution(rng)]);
        }

        return random_string;
    }

    std::string url_decode(const std::string &input)
    {
        std::string result;
        for (std::size_t i = 0; i < input.size(); ++i)
        {
            if (input[i] == '%' && i + 2 < input.size() &&
                std::isxdigit(input[i + 1]) && std::isxdigit(input[i + 2]))
            {
                result += static_cast<char>(std::stoi(input.substr(i + 1, 2), 0, 16));
                i += 2;
            }
            else if (input[i] == '+')
            {
                result += ' ';
            }
            else
            {
                result += input[i];
            }
        }
        return result;
    }

    void send(std::shared_ptr<std::string const> const &ss)
    {
        // Always add to queue
        queue_.push_back(ss);

        // Are we already writing?
        if (queue_.size() > 1)
            return;

        // We are not currently writing, so send this immediately
        ws_.async_write(
            net::buffer(*queue_.front()),
            [sp = shared_from_this()](
                beast::error_code ec, std::size_t bytes)
            {
                sp->on_write(ec, bytes);
            });
    }

    template <class Body, class Allocator>
    void
    run(http::request<Body, http::basic_fields<Allocator>> req)
    {
        // Accept the WebSocket upgrade request
        do_accept(std::move(req));
    }

    template <class Body, class Allocator>
    void
    do_accept(http::request<Body, http::basic_fields<Allocator>> req)
    {
        // Set suggested timeout settings for the websocket
        ws_.set_option(
            websocket::stream_base::timeout::suggested(
                beast::role_type::server));

        // Set a decorator to change the Server of the handshake
        ws_.set_option(
            websocket::stream_base::decorator(
                [](websocket::response_type &res)
                {
                    res.set(http::field::server,
                            std::string(BOOST_BEAST_VERSION_STRING) +
                                " advanced-server-flex");
                }));

        // Accept the websocket handshake
        ws_.async_accept(
            req,
            beast::bind_front_handler(
                &websocket_session::on_accept,
                shared_from_this()));
    }

    void
    on_accept(beast::error_code ec)
    {
        if (ec)
            return fail(ec, "accept");

        connection_id = generate_random_string(16);
        state_->connect(connection_id, this);

        do_read();
    }

    void
    do_read()
    {
        ws_.async_read(
            buffer_,
            [sp = shared_from_this()](
                beast::error_code ec, std::size_t bytes)
            {
                sp->on_read(ec, bytes);
            });
    }

    void
    on_read(
        beast::error_code ec,
        std::size_t bytes_transferred)
    {
        boost::ignore_unused(bytes_transferred);

        if (ec == websocket::error::closed)
            return;

        if (ec)
            fail(ec, "read");

        // Send to all connections
        state_->broadcast(beast::buffers_to_string(buffer_.data()));

        // Clear the buffer
        buffer_.consume(buffer_.size());

        // Read another message
        ws_.async_read(
            buffer_,
            [sp = shared_from_this()](
                beast::error_code ec, std::size_t bytes)
            {
                sp->on_read(ec, bytes);
            });
    }

    void
    on_write(
        beast::error_code ec,
        std::size_t bytes_transferred)
    {
        // Handle the error, if any
        if (ec)
            return fail(ec, "write");

        // Remove the string from the queue
        queue_.erase(queue_.begin());

        // Send the next message if any
        if (!queue_.empty())
            ws_.async_write(
                net::buffer(*queue_.front()),
                [sp = shared_from_this()](
                    beast::error_code ec, std::size_t bytes)
                {
                    sp->on_write(ec, bytes);
                });
    }
};

#endif