#include "link.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "protocol.h"

#if defined(_WIN32)
#include <winsock2.h>
using socket_t = SOCKET;
using socket_length_t = int;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
using socket_t = int;
using socket_length_t = ssize_t;
#endif

namespace
{

[[noreturn]] void exit_with( const char *reason, const int code )
{
    std::fprintf( stderr, "cdda3d: %s\n", reason );
    std::fflush( stderr );
    // Skip destructors and atexit handlers: the game may be in any state.
    std::_Exit( code );
}

socket_t connect_to_client()
{
#if defined(_WIN32)
    WSADATA wsa_data;
    if( WSAStartup( MAKEWORD( 2, 2 ), &wsa_data ) != 0 ) {
        exit_with( "could not start Winsock", EXIT_FAILURE );
    }
#endif
    const char *port_text = std::getenv( "CDDA3D_PORT" );
    if( port_text == nullptr ) {
        exit_with( "CDDA3D_PORT is not set. Start the game through its client.", EXIT_FAILURE );
    }

    const socket_t sock = socket( AF_INET, SOCK_STREAM, 0 );
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons( static_cast<uint16_t>( std::atoi( port_text ) ) );
    address.sin_addr.s_addr = htonl( INADDR_LOOPBACK );
    if( connect( sock, reinterpret_cast<const sockaddr *>( &address ), sizeof( address ) ) != 0 ) {
        exit_with( "could not connect to the client", EXIT_FAILURE );
    }
    const int enabled = 1;
    setsockopt( sock, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>( &enabled ),
                sizeof( enabled ) );
    return sock;
}

void send_all( const socket_t sock, const std::string &bytes )
{
    size_t sent = 0;
    while( sent < bytes.size() ) {
        const socket_length_t result = send( sock, bytes.data() + sent,
                                             static_cast<int>( bytes.size() - sent ), 0 );
        if( result <= 0 ) {
            exit_with( "the client closed the connection", EXIT_SUCCESS );
        }
        sent += static_cast<size_t>( result );
    }
}

socket_t connection()
{
    static const socket_t sock = [] {
        const socket_t connected = connect_to_client();
        send_all( connected, cdda3d::hello_message() + '\n' );
        return connected;
    }();
    return sock;
}

bool wait_until_readable( const int timeout_ms )
{
    fd_set readable;
    FD_ZERO( &readable );
    FD_SET( connection(), &readable );

    timeval limit{};
    limit.tv_sec = timeout_ms / 1000;
    limit.tv_usec = ( timeout_ms % 1000 ) * 1000;

    const int ready = select( static_cast<int>( connection() ) + 1, &readable, nullptr, nullptr,
                              timeout_ms < 0 ? nullptr : &limit );
    return ready > 0;
}

// Bytes received from the client that do not form a complete line yet.
std::string pending;

std::optional<std::string> take_line()
{
    const size_t end = pending.find( '\n' );
    if( end == std::string::npos ) {
        return std::nullopt;
    }
    std::string line = pending.substr( 0, end );
    pending.erase( 0, end + 1 );
    if( !line.empty() && line.back() == '\r' ) {
        line.pop_back();
    }
    return line;
}

void receive_more()
{
    char buffer[4096];
    const socket_length_t received = recv( connection(), buffer, sizeof( buffer ), 0 );
    if( received <= 0 ) {
        exit_with( "the client closed the connection", EXIT_SUCCESS );
    }
    pending.append( buffer, static_cast<size_t>( received ) );
}

} // namespace

namespace cdda3d
{

void send_line( const std::string &text )
{
    send_all( connection(), text + '\n' );
}

std::optional<std::string> receive_line( const int timeout_ms )
{
    using clock = std::chrono::steady_clock;
    const clock::time_point deadline = clock::now() + std::chrono::milliseconds( timeout_ms );

    while( true ) {
        if( std::optional<std::string> line = take_line() ) {
            return line;
        }
        int remaining_ms = -1;
        if( timeout_ms >= 0 ) {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>
                                   ( deadline - clock::now() ).count();
            remaining_ms = remaining > 0 ? static_cast<int>( remaining ) : 0;
        }
        if( !wait_until_readable( remaining_ms ) ) {
            return std::nullopt;
        }
        receive_more();
    }
}

} // namespace cdda3d
