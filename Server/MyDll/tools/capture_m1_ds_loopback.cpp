#include <windows.h>
#include <winsock2.h>

#include "../src/Protocol/DataServerCharacter.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace
{
namespace DS = MyDll::Protocol::DataServer;

enum
{
    ShortFrame = 0xc1,
    WideFrame = 0xc2,
    ShortHeaderBytes = 3,
    WideHeaderBytes = 4,
    MaxFrameBytes = 0xffff,
    ReadBytes = 4096,
    SecondChannelOffset = 2,
    ListenerBacklog = 4,
    MinPort = 1024,
    MaxConnections = 8
};

class Socket
{
public:
    explicit Socket(SOCKET socket) : m_socket(socket) {}

    ~Socket()
    {
        if (Valid())
            closesocket(m_socket);
    }

    SOCKET Get() const
    {
        return m_socket;
    }

    bool Valid() const
    {
        return m_socket != INVALID_SOCKET;
    }

    SOCKET Release()
    {
        const SOCKET socket = m_socket;
        m_socket = INVALID_SOCKET;
        return socket;
    }

private:
    Socket(const Socket&);
    Socket& operator=(const Socket&);

    SOCKET m_socket;
};

struct Capture
{
    DS::ExpectedCharacterReply expected;
    const char* output;
    LONG attempted;
};

bool WriteFrame(const char* path, const unsigned char* frame, unsigned size)
{
    char temporary[MAX_PATH];
    sprintf(temporary, "%s.tmp", path);
    HANDLE file = CreateFileA(temporary, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return false;

    DWORD written = 0;
    const bool complete = WriteFile(file, frame, size, &written, NULL) && written == size;
    if (CloseHandle(file) && complete && MoveFileA(temporary, path))
        return true;
    DeleteFileA(temporary);
    return false;
}

bool SaveMatchingFrame(Capture& capture, unsigned port, const unsigned char* frame, unsigned size)
{
    if (size != DS::CharacterReplyBytes)
        return false;
    DS::ExpectedCharacterReply expected = capture.expected;
    expected.index = frame[DS::CharacterReplyIndexOffset] | (frame[DS::CharacterReplyIndexOffset + 1] << 8);
    if (!DS::MatchesCharacterReply(frame, size, expected))
        return false;
    if (InterlockedExchange(&capture.attempted, 1) == 0)
    {
        if (WriteFrame(capture.output, frame, size))
            printf("LOAD_REPLY upstream=%u bytes=%u index=%u\n", port, size, expected.index);
        else
            printf("OBSERVATION_STOP output write failed\n");
        fflush(stdout);
    }
    return true;
}

class ReplyFramer
{
public:
    ReplyFramer() : m_used(0), m_size(0), m_open(true) {}

    void Observe(Capture& capture, unsigned port, const char* data, unsigned length);

private:
    bool Append(unsigned char value);

    unsigned char m_frame[MaxFrameBytes];
    unsigned m_used;
    unsigned m_size;
    bool m_open;
};

bool ReplyFramer::Append(unsigned char value)
{
    if (!m_used && value != ShortFrame && value != WideFrame)
        return false;
    m_frame[m_used++] = value;
    if (m_used == 2 && m_frame[0] == ShortFrame)
    {
        m_size = m_frame[1];
        return m_size >= ShortHeaderBytes;
    }
    if (m_used == 3 && m_frame[0] == WideFrame)
    {
        m_size = (m_frame[1] << 8) | m_frame[2];
        return m_size >= WideHeaderBytes;
    }
    return true;
}

void ReplyFramer::Observe(Capture& capture, unsigned port, const char* data, unsigned length)
{
    if (!m_open || InterlockedExchangeAdd(&capture.attempted, 0))
        return;
    for (unsigned i = 0; i < length; ++i)
    {
        if (!Append(static_cast<unsigned char>(data[i])))
        {
            m_open = false;
            printf("OBSERVATION_STOP upstream=%u invalid frame header\n", port);
            fflush(stdout);
            return;
        }
        if (m_used != m_size)
            continue;
        if (SaveMatchingFrame(capture, port, m_frame, m_size))
        {
            m_open = false;
            return;
        }
        m_used = 0;
        m_size = 0;
    }
}

struct Direction
{
    SOCKET from;
    SOCKET to;
    Capture* capture;
    unsigned port;
};

bool SendAll(SOCKET socket, const char* data, int size)
{
    while (size > 0)
    {
        const int sent = send(socket, data, size, 0);
        if (sent <= 0)
            return false;
        data += sent;
        size -= sent;
    }
    return true;
}

DWORD WINAPI Forward(void* context)
{
    const Direction& direction = *static_cast<Direction*>(context);
    ReplyFramer framer;
    char buffer[ReadBytes];
    for (;;)
    {
        const int count = recv(direction.from, buffer, sizeof(buffer), 0);
        if (!count)
        {
            shutdown(direction.to, SD_SEND);
            return 0;
        }
        if (count < 0 || !SendAll(direction.to, buffer, count))
        {
            shutdown(direction.from, SD_BOTH);
            shutdown(direction.to, SD_BOTH);
            return 1;
        }
        if (direction.capture)
            framer.Observe(*direction.capture, direction.port, buffer, count);
    }
}

sockaddr_in Loopback(unsigned port)
{
    sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<unsigned short>(port));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return address;
}

bool Connect(const Socket& upstream, unsigned port)
{
    const sockaddr_in address = Loopback(port);
    return upstream.Valid() &&
           connect(upstream.Get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0;
}

struct Connection
{
    SOCKET client;
    unsigned upstream;
    Capture* capture;
};

LONG s_connections;

void Relay(const Socket& client, Capture& capture, unsigned port)
{
    const Socket upstream(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (!Connect(upstream, port))
    {
        printf("RELAY_ERROR upstream=%u connect failed\n", port);
        fflush(stdout);
        return;
    }
    printf("RELAY_UP upstream=%u\n", port);
    fflush(stdout);

    Direction request = {client.Get(), upstream.Get(), NULL, port};
    Direction reply = {upstream.Get(), client.Get(), &capture, port};
    HANDLE thread = CreateThread(NULL, 0, &Forward, &request, 0, NULL);
    if (!thread)
        return;
    Forward(&reply);
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
}

DWORD WINAPI RunConnection(void* context)
{
    const Connection session = *static_cast<Connection*>(context);
    HeapFree(GetProcessHeap(), 0, context);
    {
        const Socket client(session.client);
        Relay(client, *session.capture, session.upstream);
    }
    InterlockedDecrement(&s_connections);
    return 0;
}

void AcceptConnection(SOCKET listener, unsigned upstream, Capture& capture)
{
    Socket client(accept(listener, NULL, NULL));
    if (!client.Valid() || InterlockedExchangeAdd(&s_connections, 0) >= MaxConnections)
        return;
    Connection* const session = static_cast<Connection*>(HeapAlloc(GetProcessHeap(), 0, sizeof(Connection)));
    if (!session)
        return;
    session->client = client.Release();
    session->upstream = upstream;
    session->capture = &capture;
    InterlockedIncrement(&s_connections);
    HANDLE thread = CreateThread(NULL, 0, &RunConnection, session, 0, NULL);
    if (thread)
    {
        CloseHandle(thread);
        return;
    }
    closesocket(session->client);
    HeapFree(GetProcessHeap(), 0, session);
    InterlockedDecrement(&s_connections);
}

SOCKET Listen(unsigned port)
{
    Socket listener(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    const sockaddr_in address = Loopback(port);
    if (!listener.Valid() || bind(listener.Get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) ||
        listen(listener.Get(), ListenerBacklog))
        return INVALID_SOCKET;
    return listener.Release();
}

int Serve(unsigned listenPort, unsigned upstream, const char* stop, Capture& capture)
{
    const Socket first(Listen(listenPort));
    const Socket second(Listen(listenPort + SecondChannelOffset));
    if (!first.Valid() || !second.Valid())
    {
        printf("RELAY_ERROR listen failed\n");
        return 3;
    }
    printf("RELAY_READY pid=%lu ports=%u,%u\n", GetCurrentProcessId(), listenPort, listenPort + SecondChannelOffset);
    fflush(stdout);
    while (GetFileAttributesA(stop) == MAXDWORD || InterlockedExchangeAdd(&s_connections, 0))
    {
        fd_set pending;
        pending.fd_count = 2;
        pending.fd_array[0] = first.Get();
        pending.fd_array[1] = second.Get();
        timeval timeout = {1, 0};
        if (select(0, &pending, NULL, NULL, &timeout) == SOCKET_ERROR)
            return 4;
        if (FD_ISSET(first.Get(), &pending))
            AcceptConnection(first.Get(), upstream, capture);
        if (FD_ISSET(second.Get(), &pending))
            AcceptConnection(second.Get(), upstream + SecondChannelOffset, capture);
    }
    printf("RELAY_STOPPED\n");
    return 0;
}

unsigned ReadPort(const char* text)
{
    char* end;
    const unsigned long port = strtoul(text, &end, 10);
    return *text && !*end && port >= MinPort && port <= 0xffff - SecondChannelOffset ? port : 0;
}

bool CopyIdentity(const char* text, char (&identity)[DS::CharacterIdentityBytes])
{
    const size_t size = strlen(text);
    if (!size || size > sizeof(identity))
        return false;
    memcpy(identity, text, size);
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 7)
    {
        printf("Usage: relay LISTEN_BASE UPSTREAM_BASE ACCOUNT CHARACTER OUTPUT STOP_FILE\n");
        return 2;
    }
    const unsigned listen = ReadPort(argv[1]);
    const unsigned upstream = ReadPort(argv[2]);
    Capture capture;
    memset(&capture, 0, sizeof(capture));
    capture.output = argv[5];
    if (!listen || !upstream ||
        (listen <= upstream + SecondChannelOffset && upstream <= listen + SecondChannelOffset) ||
        !CopyIdentity(argv[3], capture.expected.account) || !CopyIdentity(argv[4], capture.expected.character) ||
        !*argv[5] || strlen(argv[5]) + sizeof(".tmp") > MAX_PATH || !*argv[6] || !lstrcmpiA(argv[5], argv[6]) ||
        GetFileAttributesA(argv[5]) != MAXDWORD || GetFileAttributesA(argv[6]) != MAXDWORD)
        return 2;

    WSADATA winsock;
    if (WSAStartup(MAKEWORD(2, 2), &winsock))
        return 3;
    const int status = Serve(listen, upstream, argv[6], capture);
    if (!InterlockedExchangeAdd(&s_connections, 0))
        WSACleanup();
    return status;
}
