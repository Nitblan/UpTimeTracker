CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra -std=c11
PREFIX  ?= /usr/local

all: tracker UpTime

tracker: src/tracker.c
	$(CC) $(CFLAGS) -o $@ $<

UpTime: src/report.c
	$(CC) $(CFLAGS) -o $@ $<

# sudo make install
install: all
	install -d /opt/UpTime/bin /opt/UpTime/state
	install -m 755 tracker /opt/UpTime/bin/tracker
	install -m 755 UpTime $(PREFIX)/bin/UpTime
	install -m 644 systemd/uptime-tracker.service /etc/systemd/system/uptime-tracker.service
	touch /opt/UpTime/sessions.log
	systemctl daemon-reload
	systemctl enable --now uptime-tracker.service
	@echo ""
	@echo "Demonio Listo. 'UpTime' para ver tus estadisticas :)."

# sudo make uninstall  (conserva /opt/UpTime/sessions.log por si quieres tus datos)
uninstall:
	-systemctl disable --now uptime-tracker.service
	rm -f /etc/systemd/system/uptime-tracker.service
	rm -f $(PREFIX)/bin/UpTime
	rm -f /opt/UpTime/bin/tracker
	systemctl daemon-reload

clean:
	rm -f tracker UpTime

.PHONY: all install uninstall clean
