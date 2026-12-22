// config.hpp — сохранение/загрузка конфигурации сети в текстовый файл.
#pragma once

#include "core.hpp"
#include "network.hpp"

inline std::string gConfigPath = "sao.conf";

bool configSave(const std::string& path, std::string* err = nullptr);
bool configLoad(const std::string& path, std::string* err = nullptr);
bool configFileExists(const std::string& path);
