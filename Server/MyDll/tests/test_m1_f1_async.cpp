#include "M1CustomDbRoundTrip.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <winsock.h>

namespace
{
using namespace MyDll::Boot;

const unsigned short CustomDbPort = 55079;
const unsigned TestSlot = 4801;
const unsigned long FirstGeneration = 7;
const DWORD WaitBudgetMs = 2500;
const DWORD OwnerCheckBudgetMs = 250;
const DWORD ReplyPollMs = 5;

class Endpoint
{
public:
    Endpoint()
    {
        m_listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        assert(m_listener != INVALID_SOCKET);
        sockaddr_in address;
        memset(&address, 0, sizeof(address));
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(CustomDbPort);
        assert(bind(m_listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
        assert(listen(m_listener, 1) == 0);
    }

    ~Endpoint()
    {
        closesocket(m_listener);
    }

    SOCKET AcceptRequest(const unsigned char* expected, unsigned size) const
    {
        fd_set ready;
        ready.fd_count = 1;
        ready.fd_array[0] = m_listener;
        timeval limit = {WaitBudgetMs / 1000, (WaitBudgetMs % 1000) * 1000};
        assert(select(0, &ready, NULL, NULL, &limit) == 1);
        const SOCKET peer = accept(m_listener, NULL, NULL);
        assert(peer != INVALID_SOCKET);
        assert(setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&WaitBudgetMs),
                          sizeof(WaitBudgetMs)) == 0);
        unsigned char received[MyDll::Protocol::CustomDb::SaveRequestBytes];
        assert(size <= sizeof(received));
        unsigned offset = 0;
        while (offset < size)
        {
            const int bytes = recv(peer, reinterpret_cast<char*>(received + offset), size - offset, 0);
            assert(bytes > 0);
            offset += bytes;
        }
        assert(memcmp(received, expected, size) == 0);
        return peer;
    }

private:
    Endpoint(const Endpoint&);
    Endpoint& operator=(const Endpoint&);
    SOCKET m_listener;
};

void WaitForResult(M1F1Job& job, M1F1Result& result, CharacterLoadDelivery& reply)
{
    const DWORD started = GetTickCount();
    while (!TakeM1F1Job(job, result, reply))
    {
        assert(GetTickCount() - started < WaitBudgetMs);
        Sleep(ReplyPollMs);
    }
}

void OwnerCanContinueWithAValidReplyOutstanding(const Endpoint& endpoint, const CharacterLoadRequest& request)
{
    M1F1Job job = {0};
    assert(StartM1F1Job(job, FirstGeneration, request));
    const SOCKET peer = endpoint.AcceptRequest(request, sizeof(request));

    M1F1Result result;
    CharacterLoadDelivery reply;
    const DWORD started = GetTickCount();
    assert(!TakeM1F1Job(job, result, reply));
    assert(GetTickCount() - started < OwnerCheckBudgetMs);
    assert(!StartM1F1Job(job, FirstGeneration + 1, request));

    unsigned char success[MyDll::Protocol::CustomDb::LoadSuccessBytes] = {sizeof(success), 0, 0xf1};
    memcpy(success + 3, request + 3, sizeof(request) - 3);
    assert(send(peer, reinterpret_cast<const char*>(success), sizeof(success), 0) == sizeof(success));
    shutdown(peer, SD_SEND);
    WaitForResult(job, result, reply);
    assert(result == M1F1ReplyReady && reply.originGeneration == FirstGeneration);
    assert(reply.length == sizeof(success) && memcmp(reply.frame, success, sizeof(success)) == 0);
    closesocket(peer);
}

void EofBeforeAReplyDoesNotProduceADelivery(const Endpoint& endpoint, const CharacterLoadRequest& request)
{
    M1F1Job job = {0};
    assert(StartM1F1Job(job, FirstGeneration + 1, request));
    const SOCKET peer = endpoint.AcceptRequest(request, sizeof(request));
    shutdown(peer, SD_SEND);
    M1F1Result result;
    CharacterLoadDelivery reply;
    WaitForResult(job, result, reply);
    assert(result == M1F1NoReply && reply.length == 0);
    closesocket(peer);
}

struct SaveReceipt
{
    unsigned slot;
    unsigned long epoch;
    M1F4Result result;
    unsigned calls;
};

SaveReceipt s_save;

void RecordSave(unsigned slot, unsigned long epoch, M1F4Result result)
{
    s_save.slot = slot;
    s_save.epoch = epoch;
    s_save.result = result;
    ++s_save.calls;
}

void WaitForSave(M1F4Job& job, unsigned calls, unsigned long epoch, M1F4Result expected)
{
    const DWORD started = GetTickCount();
    while (!M1F4JobIdle(job))
    {
        assert(GetTickCount() - started < WaitBudgetMs);
        Sleep(ReplyPollMs);
    }
    assert(s_save.calls == calls && s_save.epoch == epoch && s_save.slot == TestSlot && s_save.result == expected);
}

void SaveWorkerOwnsItsSnapshotAndWaitsOffThreadForTheReceipt(const Endpoint& endpoint,
                                                             const CharacterSaveRequest& expected)
{
    M1F4Job job = {0};
    CharacterSaveRequest request;
    memcpy(request, expected, sizeof(request));
    assert(StartM1F4Job(job, TestSlot, FirstGeneration, request, &RecordSave));
    memset(request, 0xff, sizeof(request));
    const SOCKET peer = endpoint.AcceptRequest(expected, sizeof(expected));
    assert(!M1F4JobIdle(job) && !StartM1F4Job(job, TestSlot, FirstGeneration + 1, request, &RecordSave));
    const char ack = MyDll::Protocol::CustomDb::SaveAcknowledgement;
    assert(send(peer, &ack, sizeof(ack), 0) == sizeof(ack));
    WaitForSave(job, 1, FirstGeneration, M1F4Acknowledged);
    closesocket(peer);
}

void SaveWorkerDistinguishesEofFromAnAcknowledgement(const Endpoint& endpoint, const CharacterSaveRequest& request)
{
    M1F4Job job = {0};
    assert(StartM1F4Job(job, TestSlot, FirstGeneration + 1, request, &RecordSave));
    const SOCKET peer = endpoint.AcceptRequest(request, sizeof(request));
    shutdown(peer, SD_SEND);
    WaitForSave(job, 2, FirstGeneration + 1, M1F4NoAcknowledgement);
    closesocket(peer);
}
} // namespace

int main()
{
    WSADATA data;
    assert(WSAStartup(MAKEWORD(2, 0), &data) == 0);
    {
        const Endpoint endpoint;
        const char name[MyDll::Protocol::CustomDb::CharacterNameBytes + 1] = "qsh987abc";
        CharacterLoadRequest request;
        assert(MyDll::Protocol::CustomDb::BuildLoadRequest(TestSlot, name, request));
        OwnerCanContinueWithAValidReplyOutstanding(endpoint, request);
        EofBeforeAReplyDoesNotProduceADelivery(endpoint, request);
        const MyDll::Protocol::CustomDb::SaveFields fields = {7, "", 19, 23};
        CharacterSaveRequest save;
        assert(MyDll::Protocol::CustomDb::BuildSaveRequest(TestSlot, name, fields, save));
        SaveWorkerOwnsItsSnapshotAndWaitsOffThreadForTheReceipt(endpoint, save);
        SaveWorkerDistinguishesEofFromAnAcknowledgement(endpoint, save);
    }
    WSACleanup();
    puts("PASS M1 asynchronous F1 (owner progress, complete reply then EOF, EOF before reply)");
    puts("PASS M1 asynchronous F4 (snapshot, raw acknowledgement and EOF; no SQL claim)");
    return 0;
}
