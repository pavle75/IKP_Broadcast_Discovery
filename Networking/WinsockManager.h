#ifndef NETWORKING_WINSOCKMANAGER_H
#define NETWORKING_WINSOCKMANAGER_H

class WinsockManager {
public:
	WinsockManager();
	~WinsockManager();

	bool IsInitialized() const;

	WinsockManager(const WinsockManager&) = delete;
	WinsockManager& operator=(const WinsockManager&) = delete;

private:
	bool initialized_;
};

#endif