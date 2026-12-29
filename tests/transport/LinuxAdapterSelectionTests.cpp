// Hardware-free test of the adapter choice on a machine with two adapters.
// Linked with --wrap, so that BlueZ's HCI and SDP calls see the fakes below.
#include "linux/DBusHelper.h"
#include "Exceptions.h"
#include <bluetooth/hci.h>
#include <bluetooth/hci_lib.h>
#include <bluetooth/sdp.h>
#include <bluetooth/sdp_lib.h>
#include <sys/ioctl.h>
#include <cerrno>
#include <cstdarg>
#include <stdexcept>
#include <string>

namespace {
constexpr int firstFd = 100; // adapter 0 opens as 100, adapter 1 as 101
const std::string adapters[] = {"AA:AA:AA:AA:AA:00", "AA:AA:AA:AA:AA:01"};
const std::string headphones[] = {"11:22:33:44:55:00", "11:22:33:44:55:01"}; // each on its own adapter
const std::string disconnected = "11:22:33:44:55:66";
std::string sdpSource;

void check(bool ok) { if (!ok) throw std::runtime_error("Linux adapter selection failed"); }
bdaddr_t parse(const std::string& text) { bdaddr_t address; str2ba(text.c_str(), &address); return address; }
std::string format(const bdaddr_t& address) { char text[18]; ba2str(&address, text); return text; }
std::string adapterFor(const std::string& device) {
    const bdaddr_t address = parse(device);
    return format(adapter_for_device(&address));
}
std::string sdpSourceFor(const std::string& device) {
    uint8_t uuid[16] = {};
    sdpSource.clear();
    try { sdp_getServiceChannel(device.c_str(), uuid); }
    catch (const RecoverableException&) {} // the fake SDP server never answers
    return sdpSource;
}
}
extern "C" int __wrap_hci_for_each_dev(int, int (*matches)(int, int, long), long arg) {
    for (int id : {0, 1}) if (matches(-1, id, arg)) return id;
    return -1;
}
extern "C" int __wrap_hci_open_dev(int id) { return firstFd + id; }
extern "C" int __wrap_hci_close_dev(int) { return 0; }
extern "C" int __wrap_hci_devba(int id, bdaddr_t* address) { *address = parse(adapters[id]); return 0; }
extern "C" int __wrap_ioctl(int fd, unsigned long command, ...) {
    va_list args;
    va_start(args, command);
    const auto* request = va_arg(args, const hci_conn_info_req*);
    va_end(args);
    check(command == HCIGETCONNINFO && request->type == ACL_LINK);
    if (format(request->bdaddr) == headphones[fd - firstFd]) return 0;
    errno = ENOENT;
    return -1;
}
extern "C" sdp_session_t* __wrap_sdp_connect(const bdaddr_t* source, const bdaddr_t*, uint32_t) {
    sdpSource = format(*source);
    return nullptr;
}

int main() {
    const std::string any = "00:00:00:00:00:00";
    for (int id : {0, 1}) {
        check(adapterFor(headphones[id]) == adapters[id]);
        check(sdpSourceFor(headphones[id]) == adapters[id]);
    }
    check(adapterFor(disconnected) == any);
    check(sdpSourceFor(disconnected) == any);
}
