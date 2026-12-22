// cli.hpp — консоль устройств в стиле Cisco IOS: режимы EXEC / enable / configure terminal.
#pragma once

#include "core.hpp"
#include "network.hpp"

enum CliMode {
    CLI_USER = 0,        // hostname>
    CLI_PRIV,            // hostname#
    CLI_CONFIG,          // hostname(config)#
    CLI_CONFIG_IF,       // hostname(config-if)#
    CLI_CONFIG_VLAN,     // hostname(config-vlan)#
    CLI_CONFIG_DHCP,     // hostname(dhcp-config)#
};

void        cliResetAll();
std::string cliPrompt(int dev);          // приглашение для текущего режима устройства
const char* cliModeName(int dev);        // "EXEC", "PRIV", "CONFIG", "CONFIG-IF", "CONFIG-VLAN"
bool        cliInConfig(int dev);        // true в любом из режимов конфигурации
