# EU4 4.9 RC 1 · Steam 1.37.5 · Windows x64

## Русский

Предварительная сборка для одиночной игры. Требуется установленный комплект EU4 4.8 с загрузчиком. Закройте игру, сохраните копии папки plugins и сохранений. Скопируйте DLL из plugins поверх соответствующих файлов. Оставьте свои INI. Примеры настроек находятся в examples. Для отката восстановите копию plugins. Стабильный каталог лаунчера остаётся на 4.8.

- Country исправляет синхронизацию рабочих потоков. Экспериментальные параметры секции [country] по умолчанию равны 0. Включайте по одному. opinion_serial=1 меняет планирование расчёта мнений, relation_address=1 сокращает вычисления адресов в месячном цикле. strategy_serial=1/2/3 тестирует первый, второй или оба цикла стратегии ИИ. Выигрыш последней опции не подтверждён.
- Knowledge в режиме parallel автоматически группирует страны для обработки. При 550 и более парах в предыдущей задаче поток получает до 64 стран, иначе две из разных половин списка. В parallel_shadow плагин сравнивает результаты с игрой.
- Load и Loc учитывают полное отключение в конфигурации. Добавлены тесты и инструменты профилирования.

В двух партиях по 500 дней с каждой версией цикла время одного обхода отношений снизилось с 10,89 до 6,95 мкс (1444) и с 10,93 до 6,91 мкс (1659). Ускорение всей игры не установлено. Для Knowledge в двух диагностических запусках 1659 года время подготовки флагов сократилось на 6,6–7,9%. Это отдельные измерения. Эффекты не суммируются.

При испытании более раннего варианта Knowledge в режиме parallel_shadow был вылет дипломатического ИИ. Связь с плагином не установлена. В последующей серии из 20 запусков вылет не повторился. Статус постоянных претензий после загрузки проверялся на установленной сборке, выдача новых претензий в этой версии не проверена. Исправление потери претензий не заявляется.

## English

Single-player preview for an existing EU4 4.8 installation with the loader. Close the game, back up plugins and your saves, then copy the DLLs from plugins over the matching files. Keep your INI files. The examples directory contains reference settings. Restore your plugins backup to roll back. The stable launcher catalog remains on 4.8.

- Country updates worker synchronization. The new [country] switches default to 0. Test one at a time. opinion_serial=1 changes opinion scheduling. relation_address=1 reduces address calculations in the monthly relations loop. strategy_serial=1/2/3 tests the first, second or both AI strategy loops. The strategy benefit is unconfirmed.
- Knowledge automatically assigns countries in parallel mode. Workers take up to 64 countries if the previous task processed at least 550 pairs. Otherwise they take two from opposite halves of the list. Use parallel_shadow to compare with the game.
- Load and Loc respect fully disabled configurations. Includes testing and profiling improvements.

One 500-day run per campaign and loop variant measured 10.89 to 6.95 microseconds per relations loop (1444) and 10.93 to 6.91 (1659). Overall game speedup is unconfirmed. Two separate diagnostic runs in 1659 measured 6.6–7.9% less time preparing Knowledge flags. These results cannot be added together.

An earlier Knowledge experiment in parallel_shadow saw a diplomatic AI crash. Attribution is unresolved. It did not recur in 20 follow-up runs. Existing permanent claims survived reload tests on the previously installed build. New grants remain unverified. This release does not claim to fix lost claims.

## CI

Run `python ci.py --eu4` with Python 3.11+ and Zig 0.13.0 under .tools in a clean checkout. Some build scripts install DLLs in the local Europa Universalis IV/plugins directory. Use a separate checkout away from your game.
