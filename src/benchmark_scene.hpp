#pragma once

// Populate a freshly built default room with 9 workstation/rack bays, live links,
// powered endpoints and DHCP leases. Does not read/write config or OS network.
bool prepareBenchmarkScene();
