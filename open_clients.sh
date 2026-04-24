#!/bin/bash

cd ~/course_project

echo "Сколько консольных клиентов открыть? (1-10)"
read client_count

echo "Открываю $client_count консольных окон..."

for i in $(seq 1 $client_count); do
    if command -v gnome-terminal &> /dev/null; then
        gnome-terminal --title="Консольный клиент $i" -- bash -c "./start_client.sh; exec bash"
    elif command -v xterm &> /dev/null; then
        xterm -title "Консольный клиент $i" -e "./start_client.sh" &
    else
        echo "Ошибка: не найден терминал"
        break
    fi
    sleep 0.5
done

echo "Готово! Теперь запустите сервер: ./start_server.sh"
