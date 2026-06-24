# Application name
APPLICATION = wsn-project

# Target board
BOARD ?= custom-node

# Absolute path to RIOT base directory
RIOTBASE ?= $(CURDIR)/../../RIOT-2

# Enable development helpers (safety checks, assertions)
DEVELHELP ?= 1

# Sensor shield and BME688 sensor
USEMODULE += sensor_shield
USEMODULE += bme680

# Link-layer and network interface initialization
USEMODULE += gnrc
USEMODULE += netdev_default
USEMODULE += auto_init_gnrc_netif

# IPv6 and UDP networking
USEMODULE += gnrc_udp
USEMODULE += gnrc_ipv6_router_default
USEMODULE += gnrc_icmpv6
USEMODULE += gnrc_netif

# Include util/ as an external module directory
DIRS += util

# Quiet build output by default
QUIET ?= 1

# Use a peripheral timer for delays if available
FEATURES_OPTIONAL += periph_timer

include $(RIOTBASE)/Makefile.include
