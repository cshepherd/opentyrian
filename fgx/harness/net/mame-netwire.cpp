// license:BSD-3-Clause
// A wire for tests, in place of the TUN/TAP module: Ethernet frames as UDP
// datagrams to a switch on this machine, FGX_NETSWITCH=port (netswitch.py).
// No privileges needed.
#include "netdev_module.h"

#include "modules/osdmodule.h"
#include "netdev_common.h"

#include "osdcore.h"
#include "util/hashing.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace osd {

namespace {

class netdev_wire : public network_device_base
{
public:
	netdev_wire(int port, network_handler &handler) : network_device_base(handler)
	{
		sockaddr_in to{};

		m_fd = socket(AF_INET, SOCK_DGRAM, 0);
		to.sin_family = AF_INET;
		to.sin_port = htons(port);
		to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		if (m_fd >= 0 && connect(m_fd, reinterpret_cast<sockaddr *>(&to), sizeof(to)) < 0)
		{
			close(m_fd);
			m_fd = -1;
		}
		if (m_fd >= 0)
		{
			fcntl(m_fd, F_SETFL, O_NONBLOCK);
			::send(m_fd, "", 0, 0);     // hello: the switch learns this end
		}
	}
	~netdev_wire() { if (m_fd >= 0) close(m_fd); }

	int send(void const *buf, int len) override
	{
		return m_fd < 0 ? 0 : std::max<int>(0, ::send(m_fd, buf, len, 0));
	}

protected:
	int recv_dev(uint8_t **buf) override
	{
		int len = m_fd < 0 ? 0 : ::recv(m_fd, m_buf, 1600, 0);

		if (len <= 0)
			return 0;
		if (len < 60)
		{
			std::fill_n(&m_buf[len], 60 - len, 0);
			len = 60;
		}
		const u32 fcs = util::crc32_creator::simple(m_buf, len);
		for (int i = 0; i < 4; ++i)
			m_buf[len++] = fcs >> (8 * i);
		*buf = m_buf;
		return len;
	}

private:
	int m_fd;
	uint8_t m_buf[2048];
};

class taptun_module : public osd_module, public netdev_module
{
public:
	taptun_module() : osd_module(OSD_NETDEV_PROVIDER, "taptun"), netdev_module() { }

	virtual int init(osd_interface &osd, const osd_options &options) override { return 0; }
	virtual void exit() override { }
	virtual bool probe() override { return port() != 0; }
	virtual std::unique_ptr<network_device> open_device(int id, network_handler &handler) override
	{
		if (id != 0)
			return nullptr;
		return std::make_unique<netdev_wire>(port(), handler);
	}
	virtual std::vector<network_device_info> list_devices() override
	{
		return { network_device_info{ 0, "Test switch" } };
	}

private:
	static int port()
	{
		const char *s = std::getenv("FGX_NETSWITCH");
		return s ? std::atoi(s) : 0;
	}
};

} // anonymous namespace

} // namespace osd

MODULE_DEFINITION(NETDEV_TAPTUN, osd::taptun_module)
