CC = gcc
CFLAGS = -Wall -Wextra -pthread
GTKFLAGS = $(shell pkg-config --cflags --libs gtk+-3.0)
TARGET_DIR = build

all: server client client_gui

server:
	mkdir -p $(TARGET_DIR)
	$(CC) $(CFLAGS) -o $(TARGET_DIR)/server src/server/main.c

client:
	mkdir -p $(TARGET_DIR)
	$(CC) $(CFLAGS) -o $(TARGET_DIR)/client src/client/main.c

client_gui:
	mkdir -p $(TARGET_DIR)
	$(CC) $(CFLAGS) -o $(TARGET_DIR)/chat_gui src/client/client_gui.c $(GTKFLAGS)

clean:
	rm -rf $(TARGET_DIR)/*

run-server:
	./$(TARGET_DIR)/server

run-client:
	./$(TARGET_DIR)/client

run-gui:
	./$(TARGET_DIR)/chat_gui

help:
	@echo "Доступные команды:"
	@echo "  make all        - собрать всё"
	@echo "  make server     - собрать сервер"
	@echo "  make client     - собрать консольного клиента"
	@echo "  make client_gui - собрать GUI клиента"
	@echo "  make clean      - очистить сборку"
	@echo "  make run-gui    - запустить GUI клиента"
