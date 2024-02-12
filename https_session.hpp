#include "base.hpp"
#include "websocket_session.hpp"
#include <queue>

class https_session : public std::enable_shared_from_this<https_session>
{
    beast::ssl_stream<beast::tcp_stream> stream_;
    beast::flat_buffer buffer_;
    std::shared_ptr<std::string const> doc_root_;
    boost::optional<http::request_parser<http::string_body>> parser_;
    static constexpr std::size_t queue_limit = 8; // max responses
    std::queue<http::message_generator> response_queue_;
    ssl::context &ctx_;

public:
    // Take ownership of the socket
    explicit https_session(
        tcp::socket &&socket,
        ssl::context &ctx,
        std::shared_ptr<std::string const> const &doc_root)
        : stream_(std::move(socket), ctx), ctx_(ctx), doc_root_(doc_root)
    {
    }

    beast::ssl_stream<beast::tcp_stream>
    release_stream()
    {
        return std::move(stream_);
    }


    void
    run()
    {
        net::dispatch(
            stream_.get_executor(),
            beast::bind_front_handler(
                &https_session::on_run,
                shared_from_this()));
    }

    void
    on_run()
    {
        beast::get_lowest_layer(stream_).expires_after(
            std::chrono::seconds(30));

        // Perform the SSL handshake
        stream_.async_handshake(
            ssl::stream_base::server,
            beast::bind_front_handler(
                &https_session::on_handshake,
                shared_from_this()));
    }

    void
    on_handshake(beast::error_code ec)
    {
        if (ec)
            return fail(ec, "handshake");

        do_read();
    }

    void
    do_read()
    {
        parser_.emplace();

        parser_->body_limit(10000);

        // Set the timeout.
        beast::get_lowest_layer(stream_).expires_after(std::chrono::seconds(30));

        http::async_read(
            stream_,
            buffer_,
            *parser_,
            beast::bind_front_handler(
                &https_session::on_read,
                shared_from_this()));
    }

    void
    on_read(
        beast::error_code ec,
        std::size_t bytes_transferred)
    {
        boost::ignore_unused(bytes_transferred);

        // This means they closed the connection
        if (ec == http::error::end_of_stream)
            return do_close();

        if (ec)
            return fail(ec, "read");

        // See if it is a WebSocket Upgrade
        if (websocket::is_upgrade(parser_->get()))
        {
            // Disable the timeout.
            // The websocket::stream uses its own timeout settings.
            beast::get_lowest_layer(stream_).expires_never();

            // Create a websocket session, transferring ownership
            // of both the socket and the HTTP request.
            return std::make_shared<websocket_session>(release_stream())->run(parser_->release());
        }

        // Send the response
        queue_write(handle_request(*doc_root_, parser_->release()));

        // If we aren't at the queue limit, try to pipeline another request
        if (response_queue_.size() < queue_limit)
            do_read();
    }

    void
    queue_write(http::message_generator response)
    {
        // Allocate and store the work
        response_queue_.push(std::move(response));

        // If there was no previous work, start the write loop
        if (response_queue_.size() == 1)
            do_write();
    }

    void
    send_response(http::message_generator &&msg)
    {
        bool keep_alive = msg.keep_alive();

        // Write the response
        beast::async_write(
            stream_,
            std::move(msg),
            beast::bind_front_handler(
                &https_session::on_write,
                this->shared_from_this(),
                keep_alive));
    }

    void
    do_write()
    {
        if (!response_queue_.empty())
        {
            bool keep_alive = response_queue_.front().keep_alive();

            beast::async_write(
                stream_,
                std::move(response_queue_.front()),
                beast::bind_front_handler(
                    &https_session::on_write,
                    shared_from_this(),
                    keep_alive));
        }
    }

    void
    on_write(
        bool keep_alive,
        beast::error_code ec,
        std::size_t bytes_transferred)
    {
        boost::ignore_unused(bytes_transferred);

        if(ec)
            return fail(ec, "write");

        if(! keep_alive)
        {
            // This means we should close the connection, usually because
            // the response indicated the "Connection: close" semantic.
            return do_close();
        }

        // Resume the read if it has been paused
        if(response_queue_.size() == queue_limit)
            do_read();

        response_queue_.pop();

        do_write();
    }

    void
    do_close()
    {
        beast::get_lowest_layer(stream_).expires_after(std::chrono::seconds(30));

        // Perform the SSL shutdown
        stream_.async_shutdown(
            beast::bind_front_handler(
                &https_session::on_shutdown,
                shared_from_this()));
    }

    void
    on_shutdown(beast::error_code ec)
    {
        if (ec)
            return fail(ec, "shutdown");
    }
};
