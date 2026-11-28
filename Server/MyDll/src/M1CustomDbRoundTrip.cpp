#include "M1CustomDbRoundTrip.h"

#include "CustomDbLoadDispatch.h"
#include "CustomDbLoadReceiver.h"
#include "M1OwnerLock.h"

#ifdef MYDLL_M1_SAVE_QUALIFICATION
#include <process.h>
#endif
#ifdef MYDLL_M1_RELAY_QUALIFICATION
#include <stdlib.h>
#endif
#include <string.h>
#include <winsock.h>

namespace MyDll
{
namespace Boot
{
namespace
{
const unsigned short CustomDbPort = 55079;
const DWORD RoundTripBudgetMs = 1500;
const unsigned ReadSliceBytes = 13;

#ifdef MYDLL_M1_RELAY_QUALIFICATION
const unsigned IPv4TextBytes = 16;
const unsigned IPv4Octets = 4;
const unsigned MaxOctet = 255;
unsigned long s_relayAddress;

bool PrivateRelayAddress(const char* text, unsigned long& address)
{
    unsigned long octets[IPv4Octets];
    for (unsigned i = 0; i < IPv4Octets; ++i)
    {
        if (*text < '0' || *text > '9' || (*text == '0' && text[1] >= '0' && text[1] <= '9'))
            return false;
        char* end = NULL;
        octets[i] = strtoul(text, &end, 10);
        if (octets[i] > MaxOctet || *end != (i + 1 < IPv4Octets ? '.' : '\0'))
            return false;
        text = end + 1;
    }

    const bool privateAddress = octets[0] == 10 || (octets[0] == 172 && octets[1] >= 16 && octets[1] <= 31) ||
                                (octets[0] == 192 && octets[1] == 168);
    if (!privateAddress)
        return false;
    address = (octets[0] << 24) | (octets[1] << 16) | (octets[2] << 8) | octets[3];
    return true;
}
#endif

bool CustomDbEndpoint(sockaddr_in& endpoint)
{
#ifdef MYDLL_M1_RELAY_QUALIFICATION
    if (!s_relayAddress)
        return false;
#endif
    memset(&endpoint, 0, sizeof(endpoint));
    endpoint.sin_family = AF_INET;
    endpoint.sin_port = htons(CustomDbPort);
#ifdef MYDLL_M1_RELAY_QUALIFICATION
    endpoint.sin_addr.s_addr = htonl(s_relayAddress);
#else
    endpoint.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#endif
    return true;
}

class F1RoundTrip
{
public:
    explicit F1RoundTrip(unsigned long generation);
    ~F1RoundTrip();
    bool Connect();
    bool Stage(CharacterLoadBinding& binding, const CharacterLoadTicket& ticket);
    bool Send();
    bool ReadReply();
    CustomDbLoadDispatchResult Dispatch(CharacterLoadBinding& binding);
#ifdef MYDLL_M1_ASYNC_QUALIFICATION
    M1F1Result Exchange(const CharacterLoadRequest& request, CharacterLoadDelivery& reply);
#endif
    unsigned ReplyBytes() const
    {
        return m_reply.length;
    }

private:
    F1RoundTrip(const F1RoundTrip&);
    F1RoundTrip& operator=(const F1RoundTrip&);
    static bool SendF1(void* context, unsigned long generation, const CharacterLoadRequest& request);
    bool ReadChunk(DWORD remaining);

    SOCKET m_socket;
    CharacterLoadRequest m_request;
    CRITICAL_SECTION m_lock;
    CharacterLoadDelivery m_reply;
    CustomDbLoadDispatch m_dispatch;
    CustomDbLoadReceiver m_receiver;
};

F1RoundTrip::F1RoundTrip(unsigned long generation)
    : m_socket(INVALID_SOCKET), m_dispatch(generation, &m_reply, 1, m_lock),
      m_receiver(generation, &CustomDbLoadDispatch::QueueReply, &m_dispatch)
{
    InitializeCriticalSection(&m_lock);
    memset(&m_reply, 0, sizeof(m_reply));
}

F1RoundTrip::~F1RoundTrip()
{
    if (m_socket != INVALID_SOCKET)
        closesocket(m_socket);
    DeleteCriticalSection(&m_lock);
}

bool F1RoundTrip::Connect()
{
    sockaddr_in endpoint;
    if (!CustomDbEndpoint(endpoint))
        return false;
    m_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_socket == INVALID_SOCKET)
        return false;
    const DWORD timeout = RoundTripBudgetMs;
    if (setsockopt(m_socket, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout)))
        return false;
    return connect(m_socket, reinterpret_cast<const sockaddr*>(&endpoint), sizeof(endpoint)) == 0;
}

bool F1RoundTrip::SendF1(void* context, unsigned long generation, const CharacterLoadRequest& request)
{
    F1RoundTrip& self = *static_cast<F1RoundTrip*>(context);
    if (generation != self.m_receiver.OriginGeneration())
        return false;
    memcpy(self.m_request, request, sizeof(request));
    return true;
}

bool F1RoundTrip::Stage(CharacterLoadBinding& binding, const CharacterLoadTicket& ticket)
{
    const PostSetupActions actions = {this, &SendF1, NULL};
    return binding.AdvanceTransport(m_receiver.OriginGeneration()) &&
           binding.BeginLoad(ticket, actions) == LoadSubmitted;
}

bool F1RoundTrip::Send()
{
    const int bytes = sizeof(m_request);
    return send(m_socket, reinterpret_cast<const char*>(m_request), bytes, 0) == bytes;
}

bool F1RoundTrip::ReadChunk(DWORD remaining)
{
    if (setsockopt(m_socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&remaining), sizeof(remaining)))
        return false;
    unsigned char chunk[ReadSliceBytes];
    const int bytes = recv(m_socket, reinterpret_cast<char*>(chunk), sizeof(chunk), 0);
    return bytes > 0 && m_receiver.Feed(chunk, bytes);
}

bool F1RoundTrip::ReadReply()
{
    const DWORD started = GetTickCount();
    while (!m_reply.length)
    {
        const DWORD elapsed = GetTickCount() - started;
        if (elapsed >= RoundTripBudgetMs || !ReadChunk(RoundTripBudgetMs - elapsed))
            return false;
    }
    return m_reply.originGeneration == m_receiver.OriginGeneration();
}

CustomDbLoadDispatchResult F1RoundTrip::Dispatch(CharacterLoadBinding& binding)
{
    return m_dispatch.DispatchNext(binding);
}

#ifdef MYDLL_M1_ASYNC_QUALIFICATION
M1F1Result F1RoundTrip::Exchange(const CharacterLoadRequest& request, CharacterLoadDelivery& reply)
{
    if (!Connect())
        return M1F1NotConnected;
    memcpy(m_request, request, sizeof(request));
    if (!Send())
        return M1F1NotSubmitted;
    if (!ReadReply())
        return M1F1NoReply;
    reply = m_reply;
    return M1F1ReplyReady;
}

DWORD WINAPI RunM1F1Job(void* context)
{
    M1F1Job& job = *static_cast<M1F1Job*>(context);
    F1RoundTrip connection(job.generation);
    job.result = connection.Exchange(job.request, job.reply);
    return 0;
}
#endif

#ifdef MYDLL_M1_SAVE_QUALIFICATION
bool WaitForConnect(SOCKET connection)
{
    fd_set writable, errors;
    writable.fd_count = errors.fd_count = 1;
    writable.fd_array[0] = errors.fd_array[0] = connection;
    timeval wait = {RoundTripBudgetMs / 1000, (RoundTripBudgetMs % 1000) * 1000};
    return select(0, NULL, &writable, &errors, &wait) > 0 && writable.fd_count != 0 && errors.fd_count == 0;
}

bool ConnectSaveSocket(SOCKET connection)
{
    sockaddr_in endpoint;
    if (!CustomDbEndpoint(endpoint))
        return false;
    u_long nonBlocking = 1;
    if (ioctlsocket(connection, FIONBIO, &nonBlocking))
        return false;
    if (connect(connection, reinterpret_cast<const sockaddr*>(&endpoint), sizeof(endpoint)) != 0 &&
        (WSAGetLastError() != WSAEWOULDBLOCK || !WaitForConnect(connection)))
        return false;
    u_long blocking = 0;
    return ioctlsocket(connection, FIONBIO, &blocking) == 0;
}

bool SetSaveTimeouts(SOCKET connection)
{
    const DWORD timeout = RoundTripBudgetMs;
    const char* value = reinterpret_cast<const char*>(&timeout);
    return setsockopt(connection, SOL_SOCKET, SO_SNDTIMEO, value, sizeof(timeout)) == 0 &&
           setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, value, sizeof(timeout)) == 0;
}

M1F4Result ExchangeSave(SOCKET connection, const CharacterSaveRequest& request)
{
    if (!ConnectSaveSocket(connection) || !SetSaveTimeouts(connection))
        return M1F4NotConnected;
    unsigned sent = 0;
    while (sent < sizeof(request))
    {
        const int count = send(connection, reinterpret_cast<const char*>(request + sent), sizeof(request) - sent, 0);
        if (count <= 0)
            return M1F4NotSent;
        sent += count;
    }
    unsigned char ack = 0;
    return recv(connection, reinterpret_cast<char*>(&ack), sizeof(ack), 0) == sizeof(ack) &&
                   ack == Protocol::CustomDb::SaveAcknowledgement
               ? M1F4Acknowledged
               : M1F4NoAcknowledgement;
}

unsigned __stdcall RunM1F4Job(void* context)
{
    const M1F4Job& job = *static_cast<const M1F4Job*>(context);
    const SOCKET connection = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    M1F4Result result = M1F4NotConnected;
    if (connection != INVALID_SOCKET)
    {
        result = ExchangeSave(connection, job.request);
        closesocket(connection);
    }
    job.complete(job.slot, job.epoch, result);
    return 0;
}
#endif
} // namespace

#ifdef MYDLL_M1_ASYNC_QUALIFICATION
bool StartM1F1Job(M1F1Job& job, unsigned long generation, const CharacterLoadRequest& request)
{
    if (job.thread || !generation)
        return false;
    job.generation = generation;
    memcpy(job.request, request, sizeof(job.request));
    memset(&job.reply, 0, sizeof(job.reply));
    job.thread = CreateThread(NULL, 0, &RunM1F1Job, &job, 0, NULL);
    return job.thread != NULL;
}

bool TakeM1F1Job(M1F1Job& job, M1F1Result& result, CharacterLoadDelivery& reply)
{
    if (!job.thread || WaitForSingleObject(job.thread, 0) != WAIT_OBJECT_0)
        return false;
    CloseHandle(job.thread);
    job.thread = NULL;
    result = job.result;
    reply = job.reply;
    return true;
}
#endif

#ifdef MYDLL_M1_SAVE_QUALIFICATION
bool M1F4JobIdle(M1F4Job& job)
{
    if (!job.thread)
        return true;
    if (WaitForSingleObject(job.thread, 0) != WAIT_OBJECT_0)
        return false;
    CloseHandle(job.thread);
    job.thread = NULL;
    return true;
}

bool StartM1F4Job(M1F4Job& job, unsigned slot, unsigned long epoch, const CharacterSaveRequest& request,
                  M1F4Completion complete)
{
    if (!epoch || !complete || !M1F4JobIdle(job))
        return false;
    job.slot = slot;
    job.epoch = epoch;
    job.complete = complete;
    memcpy(job.request, request, sizeof(request));
    job.thread = reinterpret_cast<HANDLE>(_beginthreadex(NULL, 0, &RunM1F4Job, &job, 0, NULL));
    return job.thread != NULL;
}
#endif

#ifdef MYDLL_M1_RELAY_QUALIFICATION
bool ConfigureM1F1Relay(const char* fixtureIni)
{
    char text[IPv4TextBytes + 1];
    const DWORD size = GetPrivateProfileStringA("Fixture", "CustomDbRelayIPv4", "", text, sizeof(text), fixtureIni);
    s_relayAddress = 0;
    return size && size < IPv4TextBytes && PrivateRelayAddress(text, s_relayAddress);
}
#endif

M1F1Result QualifyM1F1(CharacterLoadBinding& binding, const CharacterLoadTicket& ticket, unsigned long generation,
                       CRITICAL_SECTION& owner, M1StillOwned stillOwned, const void* context, unsigned& replyBytes)
{
    F1RoundTrip connection(generation);
    if (!connection.Connect())
        return M1F1NotConnected;
    {
        const M1OwnerLock hold(owner);
        if (!stillOwned(context) || !connection.Stage(binding, ticket))
            return M1F1NotSubmitted;
    }
    if (!connection.Send())
        return M1F1NotSubmitted;
    if (!connection.ReadReply())
        return M1F1NoReply;
    replyBytes = connection.ReplyBytes();
    const M1OwnerLock hold(owner);
    if (!stillOwned(context) || !binding.OwnsCurrentOccupant(ticket))
        return M1F1OwnershipLost;
    return connection.Dispatch(binding) == LoadDispatchApplied && stillOwned(context) &&
                   binding.OwnsCurrentOccupant(ticket)
               ? M1F1Applied
               : M1F1NotApplied;
}
} // namespace Boot
} // namespace MyDll
