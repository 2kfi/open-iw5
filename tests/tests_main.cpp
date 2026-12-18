#include <iostream>

int run_client_config_tests();
int run_master_endpoint_tests();
int run_master_server_protocol_tests();
int run_master_heartbeat_schedule_tests();

int main()
{
	int failures = 0;

	failures += run_client_config_tests();
	failures += run_master_endpoint_tests();
	failures += run_master_server_protocol_tests();
	failures += run_master_heartbeat_schedule_tests();

	if (failures == 0)
	{
		std::cout << "all tests passed\n";
	}

	return failures == 0 ? 0 : 1;
}
