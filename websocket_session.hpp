#ifndef IR_WEBSOCKET_SERVER_WEBSOCKET_SESSION_HPP
#define IR_WEBSOCKET_SERVER_WEBSOCKET_SESSION_HPP
#include "beast.hpp"
#include "shared_state.hpp"
#include "include/jwt-cpp/traits/boost-json/defaults.h"
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>
#include <iostream>
#include <boost/smart_ptr.hpp>
#include <boost/asio/strand.hpp>

// Forward declaration
class shared_state;

/** Represents an active WebSocket connection to the server
 */
class websocket_session : public boost::enable_shared_from_this<websocket_session>
{
    beast::flat_buffer buffer_;
    websocket::stream<beast::ssl_stream<beast::tcp_stream>> ws_;
    boost::shared_ptr<shared_state> state_;
    std::vector<boost::shared_ptr<std::string const>> queue_;

    void fail(beast::error_code ec, char const *what);
    void on_accept(beast::error_code ec);
    void do_read(beast::error_code ec, std::size_t bytes_transferred);
    void on_read(beast::error_code ec, std::size_t bytes_transferred);
    void on_write(beast::error_code ec, std::size_t bytes_transferred);
    void on_write_401(beast::error_code ec, std::size_t bytes_transferred);
    void on_close(beast::error_code ec);
    void handleAction(const std::string &buffer);

public:
    std::string connection_id;
    std::string user_id;
    std::string account_id;
    std::string platform;

    websocket_session(
        beast::ssl_stream<beast::tcp_stream> &&stream,
        boost::shared_ptr<shared_state> const &state);

    ~websocket_session();

    template <class Body, class Allocator>
    void
    run(http::request<Body, http::basic_fields<Allocator>> req);

    // Send a message
    void
    send(boost::shared_ptr<std::string const> const &ss);

private:
    std::string
    generate_random_string(int length);

    std::string
    url_decode(const std::string &input);

    void
    close_with_401(http::request<http::string_body> &req, const std::string &error_message);
};

template <class Body, class Allocator>
void websocket_session::
    run(http::request<Body, http::basic_fields<Allocator>> req)
{
    try
    {
        std::string token;
        if (req.target().find("?token=") != std::string::npos)
        {
            // Extract token from URI
            token = req.target().substr(req.target().find("?token=") + 7);
            token = url_decode(token);
        }
        const auto decoded_jwt = jwt::decode<jwt::traits::boost_json>(token);
        user_id = decoded_jwt.get_payload_claim("iss").as_string();
        account_id = decoded_jwt.get_payload_claim("aud").as_string();
        platform = decoded_jwt.get_payload_claim("platform").as_string();
        const auto verify = jwt::verify<jwt::traits::boost_json>()
            .with_type("JWT")
            .allow_algorithm(jwt::algorithm::hs256{state_->SHARED_JWT_SECRET_KEY})
            .with_issuer(user_id)
            .with_audience(account_id)
            .with_claim("platform",jwt::basic_claim<jwt::traits::boost_json>(jwt::traits::boost_json::string_type(platform)));
        verify.verify(decoded_jwt);

        std::cout << "succeed!" << '\n';
        ws_.async_accept(
            req,
            std::bind(
                &websocket_session::on_accept,
                shared_from_this(),
                std::placeholders::_1));
    }
    catch (const std::exception &e)
    {
        std::cerr << "token error :" << e.what() << '\n';
        close_with_401(req, e.what());
    }
}

#endif
