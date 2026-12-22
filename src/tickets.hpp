// tickets.hpp — заявки (квесты) офиса: условия проверяются по реальному состоянию сети.
#pragma once

#include "core.hpp"
#include "network.hpp"

struct TicketInfo {
    std::string id;
    std::string title;
    std::string desc;
    std::string hint;
};

const std::vector<TicketInfo>& ticketsAll();
bool ticketDone(const std::string& id);
bool ticketDoneCached(const std::string& id); // last periodic observation for UI, no network search
int  ticketsDoneCount();
void ticketsRefresh();     // вызывать периодически: выдаёт тост о только что выполненной заявке
