#include <windows.h>
#include <winsock.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace
{
const DWORD BudgetMs = 2500;
const unsigned MinPort = 1024;
const unsigned MaxPort = 65535;
const unsigned TokenBytes = 24;
const char Hex[] = "0123456789abcdef";

class ProbeSocket
{
public:
    explicit ProbeSocket(int kind) : m_socket(socket(AF_INET, kind, 0)) {}
    ~ProbeSocket()
    {
        if (m_socket != INVALID_SOCKET)
            closesocket(m_socket);
    }
    SOCKET Get() const
    {
        return m_socket;
    }

private:
    ProbeSocket(const ProbeSocket&);
    ProbeSocket& operator=(const ProbeSocket&);
    SOCKET m_socket;
};

unsigned ParsePort(const char* text)
{
    if (!*text || strspn(text, "0123456789") != strlen(text))
        return 0;
    const unsigned long number = strtoul(text, NULL, 10);
    return number >= MinPort && number <= MaxPort ? static_cast<unsigned>(number) : 0;
}

bool IsPrivateOrLoopback(unsigned long networkAddress)
{
    const unsigned long address = ntohl(networkAddress);
    const unsigned long first = address >> 24;
    const unsigned long second = (address >> 16) & 0xff;
    return first == 10 || first == 127 || (first == 192 && second == 168) ||
           (first == 172 && second >= 16 && second <= 31);
}

int ConnectTcp(SOCKET peer, const sockaddr_in& endpoint)
{
    u_long nonblocking = 1;
    if (ioctlsocket(peer, FIONBIO, &nonblocking))
        return WSAGetLastError();
    if (connect(peer, reinterpret_cast<const sockaddr*>(&endpoint), sizeof(endpoint)))
    {
        const int error = WSAGetLastError();
        if (error != WSAEWOULDBLOCK)
            return error;
        fd_set ready = {1, {peer}};
        fd_set failed = {1, {peer}};
        timeval wait = {BudgetMs / 1000, (BudgetMs % 1000) * 1000};
        const int selected = select(0, NULL, &ready, &failed, &wait);
        if (selected <= 0)
            return selected == 0 ? WSAETIMEDOUT : WSAGetLastError();
        int result = 0;
        int bytes = sizeof(result);
        if (getsockopt(peer, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&result), &bytes))
            return WSAGetLastError();
        if (result)
            return result;
    }
    nonblocking = 0;
    return ioctlsocket(peer, FIONBIO, &nonblocking) ? WSAGetLastError() : 0;
}

int Echo(SOCKET peer, const char* token, int kind)
{
    const DWORD timeout = BudgetMs;
    if (setsockopt(peer, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout)) ||
        setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout)))
        return WSAGetLastError();
    const int sent = send(peer, token, TokenBytes, 0);
    if (sent != static_cast<int>(TokenBytes))
        return sent == SOCKET_ERROR ? WSAGetLastError() : WSAEMSGSIZE;

    char reply[TokenBytes];
    unsigned received = 0;
    const DWORD started = GetTickCount();
    do
    {
        const DWORD elapsed = GetTickCount() - started;
        if (elapsed >= BudgetMs)
            return WSAETIMEDOUT;
        const DWORD remaining = BudgetMs - elapsed;
        if (setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&remaining), sizeof(remaining)))
            return WSAGetLastError();
        const int bytes = recv(peer, reply + received, TokenBytes - received, 0);
        if (bytes <= 0)
            return bytes == SOCKET_ERROR ? WSAGetLastError() : WSAECONNRESET;
        received += bytes;
    } while (kind == SOCK_STREAM && received < TokenBytes);
    return received == TokenBytes && !memcmp(reply, token, TokenBytes) ? 0 : WSAEINVAL;
}

int Probe(unsigned long address, unsigned port, int kind, const char* token)
{
    const ProbeSocket peer(kind);
    if (peer.Get() == INVALID_SOCKET)
        return WSAGetLastError();
    sockaddr_in where;
    memset(&where, 0, sizeof(where));
    where.sin_family = AF_INET;
    where.sin_port = htons(static_cast<unsigned short>(port));
    where.sin_addr.s_addr = address;
    if (kind == SOCK_STREAM)
    {
        const int failure = ConnectTcp(peer.Get(), where);
        if (failure)
            return failure;
    }
    else if (connect(peer.Get(), reinterpret_cast<const sockaddr*>(&where), sizeof(where)))
        return WSAGetLastError();
    return Echo(peer.Get(), token, kind);
}

bool Report(HANDLE receipt, const char* protocol, int result, DWORD elapsed)
{
    char line[96];
    sprintf(line, "%s result=%s error=%d elapsed_ms=%lu\r\n", protocol, result ? "fail" : "pass", result, elapsed);
    const DWORD length = strlen(line);
    DWORD written = 0;
    return WriteFile(receipt, line, length, &written, NULL) && written == length;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 6 || strlen(argv[4]) != TokenBytes || strspn(argv[4], Hex) != TokenBytes)
        return 2;
    const unsigned tcpPort = ParsePort(argv[2]);
    const unsigned udpPort = ParsePort(argv[3]);
    const unsigned long address = inet_addr(argv[1]);
    if (!IsPrivateOrLoopback(address) || !tcpPort || !udpPort)
        return 2;

    WSADATA winsock;
    if (WSAStartup(MAKEWORD(2, 0), &winsock))
        return 3;
    const HANDLE receipt =
        CreateFileA(argv[5], GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (receipt == INVALID_HANDLE_VALUE)
    {
        WSACleanup();
        return 4;
    }

    const DWORD tcpStarted = GetTickCount();
    const int tcp = Probe(address, tcpPort, SOCK_STREAM, argv[4]);
    const bool wroteTcp = Report(receipt, "TCP", tcp, GetTickCount() - tcpStarted);
    const DWORD udpStarted = GetTickCount();
    const int udp = Probe(address, udpPort, SOCK_DGRAM, argv[4]);
    const bool wroteUdp = Report(receipt, "UDP", udp, GetTickCount() - udpStarted);
    CloseHandle(receipt);
    WSACleanup();
    return !tcp && !udp && wroteTcp && wroteUdp ? 0 : 5;
}
