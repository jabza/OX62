/* Takes the place of an OX62 program that isn't written yet: it has the right name on D-Bus and says that it is alive.
   Tests have it in Display's place too. Then the log has what Display would have told you. */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <systemd/sd-bus.h>
#include <systemd/sd-daemon.h>
#include <unistd.h>

int main(int argc, char **argv)
{
	char name[64];
	const char *what, *words;
	sd_bus *bus;
	sd_bus_message *asked;
	const char *service = strstr(argv[0], "ox62-") + strlen("ox62-");

	if (argc > 1)
		return 0;
	fprintf(stderr, "<4>%s is only a stand-in\n", argv[0]);
	snprintf(name, sizeof(name), "org.ox62.%c%s", toupper(service[0]), service + 1);
	/* Online goes by four other names, so it doesn't get this one. */
	if (sd_bus_open_system(&bus) < 0 || (sd_bus_request_name(bus, name, 0) < 0 && strcmp(service, "online")))
		return 1;
	sd_notify(0, "READY=1");
	for (;;) {
		sd_notify(0, "WATCHDOG=1");
		while (sd_bus_process(bus, &asked) > 0) {
			if (!asked)
				continue;
			if (sd_bus_message_is_method_call(asked, NULL, "Do") && sd_bus_message_read(asked, "ss", &what, &words) > 0 &&
			    !strcmp(what, "tell"))
				fprintf(stderr, "<6>%s\n", words);
			if (sd_bus_message_is_method_call(asked, NULL, NULL))
				sd_bus_reply_method_errorf(asked, SD_BUS_ERROR_NOT_SUPPORTED, "Only a stand-in");
			sd_bus_message_unref(asked);
		}
		sd_bus_wait(bus, 5000000);
	}
}
