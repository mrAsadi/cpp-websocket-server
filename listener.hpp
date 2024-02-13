
#ifndef IR_WEBSOCKET_LISTENER
#define IR_WEBSOCKET_LISTENER

#pragma once

#include "base.hpp"
#include "https_session.hpp"
#include <boost/smart_ptr.hpp>

class shared_state;

class listener : public boost::enable_shared_from_this<listener>
{
    net::io_context &ioc_;
    ssl::context &ctx_;
    tcp::acceptor acceptor_;
    boost::shared_ptr<shared_state> state_;

    void
    fail(beast::error_code ec, char const *what)
    {
        if (ec == net::ssl::error::stream_truncated)
            return;

        std::cerr << what << " | listener | : " << ec.message() << "\n";
    }

public:
    listener(
        net::io_context &ioc,
        ssl::context &ctx,
        tcp::endpoint endpoint,
        boost::shared_ptr<shared_state> const &state)
        : ioc_(ioc), ctx_(ctx), acceptor_(ioc), state_(state)
    {
        beast::error_code ec;

        // Open the acceptor
        acceptor_.open(endpoint.protocol(), ec);
        if (ec)
        {
            fail(ec, "open");
            return;
        }

        // Allow address reuse
        acceptor_.set_option(net::socket_base::reuse_address(true), ec);
        if (ec)
        {
            fail(ec, "set_option");
            return;
        }

        // Bind to the server address
        acceptor_.bind(endpoint, ec);
        if (ec)
        {
            fail(ec, "bind");
            return;
        }

        // Start listening for connections
        acceptor_.listen(
            net::socket_base::max_listen_connections, ec);
        if (ec)
        {
            fail(ec, "listen");
            return;
        }
    }

    // Start accepting incoming connections
    void
    run()
    {
        do_accept();
    }

private:
    void
    do_accept()
    {
        // The new connection gets its own strand
        acceptor_.async_accept(
            net::make_strand(ioc_),
            beast::bind_front_handler(
                &listener::on_accept,
                shared_from_this()));
    }

    void
    on_accept(beast::error_code ec, tcp::socket socket)
    {
        if (ec)
        {
            fail(ec, "accept");
            return; // To avoid infinite loop
        }
        else
        {
            // Create the session and run it
            boost::make_shared<https_session>(
                std::move(socket),
                ctx_,
                state_)
                ->run();
        }

        // Accept another connection
        do_accept();
    }
};

#endif