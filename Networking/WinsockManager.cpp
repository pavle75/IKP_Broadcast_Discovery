#include "WinsockManager.h"

#include <stdio.h>
#include <winsock2.h>

WinsockManager::WinsockManager()
    : initialized_(false) {
    WSADATA data;
    const int result = WSAStartup(MAKEWORD(2, 2), &data);

    if (result != 0) {
        printf("WSAStartup failed: %d\n", result);
        return;
    }

    initialized_ = true;
}

WinsockManager::~WinsockManager() {
    if (initialized_) {
        WSACleanup();
        initialized_ = false;
    }
}

bool WinsockManager::IsInitialized() const {
    return initialized_;
}