#ifndef IR_WEBSOCKET_SHARED_STATE
#define IR_WEBSOCKET_SHARED_STATE

#pragma once
#include "include/jwt-cpp/traits/boost-json/defaults.h"
#include "base.hpp"
#include "shared_state.hpp"
#include <boost/smart_ptr.hpp>
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <mutex>

class shared_state;

class websocket_session : public boost::enable_shared_from_this<websocket_session>
{
    websocket::stream<beast::ssl_stream<beast::tcp_stream>> ws_;
    beast::flat_buffer buffer_;
    std::vector<boost::shared_ptr<std::string const>> queue_;
    boost::shared_ptr<shared_state> state_;
    std::mutex mutex_;

    void fail(beast::error_code ec, char const *what);
    void on_accept(beast::error_code ec);
    void do_read();
    void on_read(beast::error_code ec, std::size_t bytes_transferred);
    void on_send(boost::shared_ptr<std::string const> const &ss);
    void on_write(beast::error_code ec, std::size_t bytes_transferred);

public:
    std::string connection_id;
    websocket_session(beast::ssl_stream<beast::tcp_stream> &&stream, boost::shared_ptr<shared_state> state);
    ~websocket_session();

    template <class Body, class Allocator>
    void run(http::request<Body, http::basic_fields<Allocator>> req);
    void send(boost::shared_ptr<std::string const> const& ss);

private:
    std::string generate_random_string(int length);
    std::string url_decode(const std::string &input);
};

template <class Body, class Allocator>
void websocket_session::run(http::request<Body, http::basic_fields<Allocator>> req)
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
                            "ir-websocket-server");
            }));

    // Accept the websocket handshake
    ws_.async_accept(
        req,
        beast::bind_front_handler(
            &websocket_session::on_accept,
            shared_from_this()));
}

#endif