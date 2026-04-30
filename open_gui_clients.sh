#!/bin/bash

cd /home/vanas/course_project

echo "Сколько GUI клиентов открыть? (1-10)"
read client_count

echo "Открываю $client_count GUI окон..."

for i in $(seq 1 $client_count); do
    # Запускаем GUI клиент в фоне
    ./build/chat_gui &
    sleep 1  # Пауза между запусками
done

echo "Готово! Открыто $client_count GUI клиентов"
echo "Не забудьте запустить сервер в другом терминале: ./start_server.sh"
