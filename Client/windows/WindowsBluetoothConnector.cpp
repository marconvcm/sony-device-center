#include "WindowsBluetoothConnector.h"
#include <array>
#include <utility>

void WSAStartupWrapper()
{
	int iResult;
	WSADATA wsaData;
	iResult = WSAStartup(MAKEWORD(2, 2), &wsaData);
	if (iResult != 0) {
		throw std::runtime_error("WSAStartup failed: " + std::to_string(iResult));
	}
}

WindowsBluetoothConnector::WindowsBluetoothConnector()
{
	static bool startedUp = false;
	if (!startedUp)
	{
		::WSAStartupWrapper();
		startedUp = true;
	}
}

bool WindowsBluetoothConnector::_tryConnect(SOCKET sock, const char* uuid, SOCKADDR_BTH& sab)
{
	RPC_STATUS errCode = ::UuidFromStringA(reinterpret_cast<RPC_CSTR>(const_cast<char*>(uuid)), &sab.serviceClassId);
	if (errCode != RPC_S_OK)
	{
		throw std::runtime_error("Couldn't create GUID: " + std::to_string(errCode));
	}
	return ::connect(sock, reinterpret_cast<sockaddr*>(&sab), sizeof(sab)) == 0;
}

void WindowsBluetoothConnector::connect(const std::string& addrStr)
{
	disconnect();
	_cancelled.store(false);

	SOCKADDR_BTH sab = { 0 };
	sab.addressFamily = AF_BTH;
	sab.btAddr = MACStringToLong(addrStr);

	std::array<std::pair<SonyProtocolVersion, const char*>, 2> attempts{{
		{ SonyProtocolVersion::V1, SONY_UUID },
		{ SonyProtocolVersion::V2, SONY_UUID_V2 }
	}};
	{
		std::lock_guard lock(_socketMutex);
		if (auto it = _preferredVersions.find(addrStr);
			it != _preferredVersions.end() && it->second == SonyProtocolVersion::V2)
		{
			std::swap(attempts[0], attempts[1]);
		}
	}

	int lastErr = 0;
	for (const auto& [version, uuid] : attempts)
	{
		if (_cancelled.load())
		{
			throw RecoverableException("Connection cancelled", true);
		}

		SOCKET sock = _initSocket();
		{
			std::lock_guard lock(_socketMutex);
			if (_cancelled.load())
			{
				::closesocket(sock);
				throw RecoverableException("Connection cancelled", true);
			}
			_socket = sock;
		}

		bool ok = false;
		try
		{
			ok = _tryConnect(sock, uuid, sab);
			if (!ok)
			{
				lastErr = WSAGetLastError();
			}
		}
		catch (...)
		{
			SOCKET stale = INVALID_SOCKET;
			{
				std::lock_guard lock(_socketMutex);
				if (_socket == sock)
				{
					stale = _socket;
					_socket = INVALID_SOCKET;
				}
			}
			if (stale != INVALID_SOCKET)
			{
				::closesocket(stale);
			}
			throw;
		}

		if (ok)
		{
			bool stillActive = false;
			{
				std::lock_guard lock(_socketMutex);
				stillActive = (!_cancelled.load() && _socket == sock);
				if (stillActive)
				{
					_protocolVersion = version;
					_preferredVersions[addrStr] = version;
					_connected = true;
				}
				else if (_socket == sock)
				{
					_socket = INVALID_SOCKET;
				}
				else
				{
					sock = INVALID_SOCKET;
				}
			}
			if (!stillActive)
			{
				if (sock != INVALID_SOCKET)
				{
					::shutdown(sock, SD_BOTH);
					::closesocket(sock);
				}
				throw RecoverableException("Connection cancelled", true);
			}
			return;
		}

		// A failed connect() can leave the socket unusable; close it before trying the fallback UUID.
		SOCKET stale = INVALID_SOCKET;
		{
			std::lock_guard lock(_socketMutex);
			if (_socket == sock)
			{
				stale = _socket;
				_socket = INVALID_SOCKET;
			}
		}
		if (stale != INVALID_SOCKET)
		{
			::closesocket(stale);
		}
		if (_cancelled.load())
		{
			throw RecoverableException("Connection cancelled", true);
		}
	}

	throw RecoverableException("Couldn't connect: " + std::to_string(lastErr), true);
}

WindowsBluetoothConnector::~WindowsBluetoothConnector()
{
	disconnect();
}

int WindowsBluetoothConnector::send(char* buf, size_t length)
{
	SOCKET sock = INVALID_SOCKET;
	{
		std::lock_guard lock(_socketMutex);
		sock = _socket;
	}
	if (sock == INVALID_SOCKET)
	{
		throw RecoverableException("Socket closed", true);
	}
	auto bytesSent = ::send(sock, buf, static_cast<int>(length), 0);
	if (bytesSent == SOCKET_ERROR)
	{
		throw RecoverableException("Couldn't send (" + std::to_string(WSAGetLastError()) + ")", true);
	}
	return bytesSent;
}

int WindowsBluetoothConnector::recv(char* buf, size_t length)
{
	SOCKET sock = INVALID_SOCKET;
	{
		std::lock_guard lock(_socketMutex);
		sock = _socket;
	}
	if (sock == INVALID_SOCKET)
	{
		throw RecoverableException("Socket closed", true);
	}
	auto bytesReceived = ::recv(sock, buf, static_cast<int>(length), 0);
	if (bytesReceived == SOCKET_ERROR)
	{
		int err = WSAGetLastError();
		// Surface idle read timeouts as non-fatal while connected so capability probing can continue.
		if (err == WSAETIMEDOUT && !_cancelled.load() && _connected.load())
		{
			throw RecoverableException("recv timed out", false);
		}
		throw RecoverableException("Couldn't recv (" + std::to_string(err) + ")", true);
	}
	return bytesReceived;
}

std::vector<BluetoothDevice> WindowsBluetoothConnector::getConnectedDevices()
{
	std::vector<BluetoothDevice> res;
	std::vector<BluetoothDevice> devsInRadio;

	HANDLE radio = NULL;
	BLUETOOTH_FIND_RADIO_PARAMS radioSearchParams = { sizeof(BLUETOOTH_FIND_RADIO_PARAMS) };
	HBLUETOOTH_RADIO_FIND radioFindHandle = NULL;

	// Search only for connected devices
	BLUETOOTH_DEVICE_SEARCH_PARAMS dev_search_params = {
	  sizeof(BLUETOOTH_DEVICE_SEARCH_PARAMS), 0, 0, 0, 1, 0, 15, NULL
	};

	// Iterate for available bluetooth radio devices
	radioFindHandle = BluetoothFindFirstRadio(&radioSearchParams, &radio);
	if (!radioFindHandle)
	{
		if (ERROR_NO_MORE_ITEMS == GetLastError())
		{
			throw RecoverableException(NO_BLUETOOTH_DEVICES_ERROR);
		}
		else
		{
			throw std::runtime_error("BluetoothFindFirstRadio() failed with error code " + std::to_string(GetLastError()));
		}
	}

	do {
		dev_search_params.hRadio = radio;
		devsInRadio = _findDevicesInRadio(&dev_search_params);
		res.insert(res.end(), devsInRadio.begin(), devsInRadio.end());
	} while (BluetoothFindNextRadio(radioFindHandle, &radio));

	// No more radio, close the radio handle
	if (!BluetoothFindRadioClose(radioFindHandle))
		throw std::runtime_error("BluetoothFindRadioClose(bt) failed with error code " + std::to_string(GetLastError()));

	return res;
}

void WindowsBluetoothConnector::_closeSocket(bool cancelled) noexcept
{
	if (cancelled)
	{
		_cancelled.store(true);
	}
	_connected.store(false);
	SOCKET sock = INVALID_SOCKET;
	{
		std::lock_guard lock(_socketMutex);
		sock = _socket;
		_socket = INVALID_SOCKET;
	}
	if (sock != INVALID_SOCKET)
	{
		::shutdown(sock, SD_BOTH);
		::closesocket(sock);
	}
}

void WindowsBluetoothConnector::disconnect() noexcept
{
	_closeSocket(false);
}

void WindowsBluetoothConnector::cancelPending() noexcept
{
	_closeSocket(true);
}

bool WindowsBluetoothConnector::isConnected() noexcept
{
	return this->_connected;
}

SonyProtocolVersion WindowsBluetoothConnector::getProtocolVersion() noexcept
{
	return this->_protocolVersion;
}

SOCKET WindowsBluetoothConnector::_initSocket()
{
	SOCKET sock = ::socket(AF_BTH, SOCK_STREAM, BTHPROTO_RFCOMM);
	if (sock == INVALID_SOCKET)
	{
		throw std::runtime_error("Couldn't create socket: " + std::to_string(WSAGetLastError()));
	}

	ULONG enable = TRUE;
	if (::setsockopt(sock, SOL_RFCOMM, SO_BTH_AUTHENTICATE, reinterpret_cast<char*>(&enable), sizeof(enable)))
	{
		const int err = WSAGetLastError();
		::closesocket(sock);
		throw std::runtime_error("Couldn't set SO_BTH_AUTHENTICATE: " + std::to_string(err));
	}

	if (::setsockopt(sock, SOL_RFCOMM, SO_BTH_ENCRYPT, reinterpret_cast<char*>(&enable), sizeof(enable)))
	{
		const int err = WSAGetLastError();
		::closesocket(sock);
		throw std::runtime_error("Couldn't set SO_BTH_ENCRYPT: " + std::to_string(err));
	}

	// Bound I/O operations so dead links and unanswered probes cannot block indefinitely.
	DWORD timeoutMs = 2500;
	::setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<char*>(&timeoutMs), sizeof(timeoutMs));
	::setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<char*>(&timeoutMs), sizeof(timeoutMs));

	return sock;
}

std::string WindowsBluetoothConnector::_wstringToUtf8(const std::wstring& wstr)
{
	std::string strTo;
	const int num_chars = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), wstr.length(), NULL, 0, NULL, NULL);

	if (num_chars > 0)
	{
		strTo.resize(num_chars);
		WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), wstr.length(), &strTo[0], num_chars, NULL, NULL);
	}
	return strTo;
}

std::vector<BluetoothDevice> WindowsBluetoothConnector::_findDevicesInRadio(BLUETOOTH_DEVICE_SEARCH_PARAMS* search_params)
{
	std::vector<BluetoothDevice> res;

	BLUETOOTH_DEVICE_INFO device_info = { sizeof(BLUETOOTH_DEVICE_INFO),0, };
	HBLUETOOTH_DEVICE_FIND dev_find_handle = NULL;

	// For each radio, get the first device
	dev_find_handle = BluetoothFindFirstDevice(search_params, &device_info);

	if (!dev_find_handle)
	{
		if (ERROR_NO_MORE_ITEMS == GetLastError())
		{
			//No devices were found, so we can just return an empty vector
			return res;
		}
		else
		{
			throw std::runtime_error("BluetoothFindFirstDevice() failed with error code: " + std::to_string(GetLastError()));
		}
	}

	// Get the device info
	do {
		res.emplace_back(BluetoothDevice{ _wstringToUtf8(device_info.szName), MACBytesToString(device_info.Address.rgBytes) });
	} while (BluetoothFindNextDevice(dev_find_handle, &device_info));

	// NO more device, close the device handle
	if (!BluetoothFindDeviceClose(dev_find_handle))
		throw std::runtime_error("BluetoothFindDeviceClose(bt_dev) failed with error code: " + std::to_string(GetLastError()));

	return res;
}
