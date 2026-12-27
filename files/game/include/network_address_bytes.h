/*
NETWORK_ADDRESS_BYTES.H (Halo 360 FPS)

The game keeps an address and a port as the number a PC's processor reads out of them when their bytes lie in the network's order: 127.0.0.1 is 0x0100007F,
port 5150 is 0x1E14. A PC may copy such a number into a message just as it lies in memory. The console's processor puts a number's large end first; the same
copy comes out backwards there, and what is sent to such an address goes to a stranger's machine. These go by the number's value and are right on both; on a PC
they do what the copy did.
*/

#ifndef __NETWORK_ADDRESS_BYTES_H__
#define __NETWORK_ADDRESS_BYTES_H__

static inline void network_address_put(unsigned char *bytes, unsigned long address)
{
	bytes[0] = (unsigned char)address;
	bytes[1] = (unsigned char)(address >> 8);
	bytes[2] = (unsigned char)(address >> 16);
	bytes[3] = (unsigned char)(address >> 24);
}

static inline unsigned int network_address_get(const unsigned char *bytes)
{
	return (unsigned int)bytes[0] | (unsigned int)bytes[1] << 8 | (unsigned int)bytes[2] << 16 | (unsigned int)bytes[3] << 24;
}

static inline void network_port_put(unsigned char *bytes, unsigned short port)
{
	bytes[0] = (unsigned char)port;
	bytes[1] = (unsigned char)(port >> 8);
}

static inline unsigned short network_port_get(const unsigned char *bytes)
{
	return (unsigned short)(bytes[0] | bytes[1] << 8);
}

#endif
