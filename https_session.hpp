#ifndef IR_WEBSOCKET_HTTPS
#define IR_WEBSOCKET_HTTPS
#pragma once

#include "base.hpp"
#include "include/jwt-cpp/traits/boost-json/defaults.h"
#include "shared_state.hpp"
#include <boost/smart_ptr.hpp>
#include <cstdlib>
#include <memory>

class shared_state;

class https_session : public boost::enable_shared_from_this<https_session>
{
    beast::ssl_stream<beast::tcp_stream> stream_;
    beast::flat_buffer buffer_;
    boost::shared_ptr<shared_state> state_;
    boost::optional<http::request_parser<http::string_body>> parser_;
    ssl::context &ctx_;
    void fail(beast::error_code ec, char const *what);

public:
    https_session(
        tcp::socket &&socket,
        ssl::context &ctx,
        boost::shared_ptr<shared_state> const &state);

    beast::ssl_stream<beast::tcp_stream> release_stream();
    void run();
    void on_run();
    void on_handshake(beast::error_code ec);
    void do_read();
    void on_read(beast::error_code ec,std::size_t bytes_transferred);
    void send_response(http::message_generator &&msg);
    void on_write(bool keep_alive,beast::error_code ec,std::size_t bytes_transferred);
    void do_close();
    void on_shutdown(beast::error_code ec);
};

#endif