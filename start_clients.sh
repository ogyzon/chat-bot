#!/bin/bash

echo "Запуск 3 клиентов..."
sleep 1

# Запускаем 3 клиента в новых окнах терминала
for i in 1 2 3; do
    if command -v gnome-terminal &> /dev/null; then
        gnome-terminal --title="Клиент $i" -- bash -c "./start_client.sh; exec bash"
    elif command -v xterm &> /dev/null; then
        xterm -title "Клиент $i" -e "./start_client.sh" &
    else
        echo "Не найден gnome-terminal или xterm. Запускаем в этом же окне:"
        ./start_client.sh
        break
    fi
done

echo "Клиенты запущены"
