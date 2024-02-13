#include "websocket_session.hpp"

void websocket_session::fail(beast::error_code ec, char const *what)
{
    if (ec == net::ssl::error::stream_truncated)
        return;

    if (ec == net::error::operation_aborted || ec == websocket::error::closed)
        return;

    std::cerr << what << "  | websocket_session | : " << ec.message() << "\n";
}

websocket_session::
    websocket_session(beast::ssl_stream<beast::tcp_stream> &&stream, boost::shared_ptr<shared_state> state)
    : ws_(std::move(stream)), state_(state)
{
}

websocket_session::
    ~websocket_session()
{
    // Remove this session from the list of active sessions
    state_->disconnect(this);
}

std::string websocket_session::generate_random_string(int length)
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

std::string websocket_session::url_decode(const std::string &input)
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

void websocket_session::send(boost::shared_ptr<std::string const> const &ss)
{
    // Always add to queue
    std::cout << "send started:" << ss << std::endl;
    queue_.push_back(ss);

    // Are we already writing?
    if (queue_.size() > 1)
        return;

    ws_.async_write(
        net::buffer(*queue_.front()),
        [sp = shared_from_this()](
            beast::error_code ec, std::size_t bytes)
        {
            sp->on_write(ec, bytes);
        });
    std::cout << "send end:" << ss << std::endl;
}

void websocket_session::on_accept(beast::error_code ec)
{
    std::cout << "on_accept" << std::endl;
    
    if (ec)
        return fail(ec, "accept");

    connection_id = generate_random_string(16);
    state_->connect(this);

    do_read();
}

void websocket_session::do_read()
{
    std::cout << "do_read" << std::endl;
    ws_.async_read(
        buffer_,
        [sp = shared_from_this()](
            beast::error_code ec, std::size_t bytes)
        {
            sp->on_read(ec, bytes);
        });
}

void websocket_session::on_read(
    beast::error_code ec,
    std::size_t bytes_transferred)
{
    std::cout << "on_read" << std::endl;
    boost::ignore_unused(bytes_transferred);

    if (ec == websocket::error::closed)
        return;

    if (ec)
        fail(ec, "read");
    
    state_->broadcast(beast::buffers_to_string(buffer_.data()));

    buffer_.consume(buffer_.size());

    do_read();
}

void websocket_session::on_write(
    beast::error_code ec,
    std::size_t bytes_transferred)
{
    std::cout << "on_write" << std::endl;
    // Handle the error, if any
    if (ec)
        return fail(ec, "write");

    // Remove the string from the queue
    queue_.erase(queue_.begin());

    if (!queue_.empty())
        ws_.async_write(
            net::buffer(*queue_.front()),
            [sp = shared_from_this()](
                beast::error_code ec, std::size_t bytes)
            {
                sp->on_write(ec, bytes);
            });
}