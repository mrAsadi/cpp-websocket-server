#include "listener.hpp"
#include "shared_state.hpp"
#include <iostream>
#include "common/server_certificate.hpp"
#include <thread>
#include <boost/smart_ptr.hpp>

int main(int argc, char* argv[])
{
    if (argc != 4)
    {
        std::cerr <<
            "Usage: advanced-server-flex <address> <port> <doc_root> \n" <<
            "Example:\n" <<
            "    advanced-server-flex 0.0.0.0 8080 . \n";
        return EXIT_FAILURE;
    }
    auto const address = net::ip::make_address(argv[1]);
    auto const port = static_cast<unsigned short>(std::atoi(argv[2]));
    auto const doc_root = argv[3];
    net::io_context ioc;
    ssl::context ctx{ssl::context::tlsv13};
    setup_ssl_context(ctx);
    boost::make_shared<listener>(
        ioc,
        ctx,
        tcp::endpoint{address, port},
        boost::make_shared<shared_state>(doc_root))->run();
    net::signal_set signals(ioc, SIGINT, SIGTERM);
    signals.async_wait(
        [&ioc](boost::system::error_code const&, int)
        {
            ioc.stop();
        });

    ioc.run();
    return EXIT_SUCCESS;
}
