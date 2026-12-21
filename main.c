#define _CRT_SECURE_NO_WARNINGS

#include <stdio.h>
#include <string.h>
#include <locale.h>

#define LINE_BUFFER_SIZE 256
#define MAX_EVENTS 10

typedef struct {
    int h; // час
    int m;        // минута
    int node;     // идентификатор узла
    int requests; // количество запросов
    int errors;   // количество ошибок
} Event;

/*
 * Читает и проверяет одно событие из потока.
 * Возвращает:
 *   1  - событие прочитано и проверено;
 *   0  - конец входного потока;
 *  -1  - некорректная строка/значения или ошибка чтения.
 * Структура-приёмник изменяется только при успешном разборе.
 */
int readEvent(FILE *in, Event *ev)
{
    char line[LINE_BUFFER_SIZE];
    Event parsed;
    char extra;
    size_t len;
    int fields;

    if (in == NULL || ev == NULL) {
        return -1;
    }

    if (fgets(line, sizeof line, in) == NULL) {
        return ferror(in) ? -1 : 0;
    }

    len = strlen(line);
    if (len > 0 && line[len - 1] != '\n') {
        /*
         * Строка не поместилась в буфер или это последняя строка без
         * перевода строки в конце файла. Остаток слишком длинной строки
         * отбрасывается, чтобы следующий вызов начался со следующей строки.
         */
        if (!feof(in) || len == sizeof line - 1) {
            int ch;

            while ((ch = fgetc(in)) != '\n' && ch != EOF) {
                /* отбрасываем остаток слишком длинной строки */
            }
            return -1;
        }
    }

    /* Шестое преобразование обнаруживает любые лишние символы в конце. */
    fields = sscanf(line, "%d:%d %d %d %d %c",
                    &parsed.h, &parsed.m, &parsed.node,
                    &parsed.requests, &parsed.errors, &extra);
    if (fields != 5) {
        return -1;
    }

    if (parsed.h < 0 || parsed.h > 23 ||
        parsed.m < 0 || parsed.m > 59 ||
        parsed.node < 0 ||
        parsed.requests < 0 ||
        parsed.errors < 0) {
        return -1;
    }

    *ev = parsed;
    return 1;
}

/*
 * Проверяет регламент архивации: прошло не менее 60 минут
 * или буфер заполнен не менее чем на 90%.
 */
int shouldArchive(const Event buffer[], int count, int maxEvents)
{
    int first;
    int last;
    int elapsed;

    if (count == 0) {
        return 0;
    }

    first = buffer[0].h * 60 + buffer[0].m;
    last = buffer[count - 1].h * 60 + buffer[count - 1].m;

    elapsed = last - first;
    if (elapsed < 0) {
        elapsed += 24 * 60; /* переход через сутки */
    }

    if (elapsed >= 60) {
        return 1;
    }

    if (count * 10 >= maxEvents * 9) {
        return 1;
    }

    return 0;
}

/* Дубликаты: совпадают идентификатор узла и количество запросов. */
int isDuplicate(Event a, Event b)
{
    return a.node == b.node && a.requests == b.requests;
}

/*
 * Копирует уникальные записи в destination, сохраняя порядок первого появления.
 * Возвращает количество уникальных записей.
 */
int filterDuplicates(const Event source[], int count, Event destination[], int *duplicatesRemoved)
{
    int uniqueCount = 0;
    int removed = 0;
    int i;
    int j;

    for (i = 0; i < count; ++i) {
        int duplicate = 0;

        for (j = 0; j < uniqueCount; ++j) {
            if (isDuplicate(source[i], destination[j])) {
                duplicate = 1;
                break;
            }
        }

        if (duplicate) {
            ++removed;
        } else {
            destination[uniqueCount++] = source[i];
        }
    }

    if (duplicatesRemoved != NULL) {
        *duplicatesRemoved = removed;
    }

    return uniqueCount;
}

/* Выводит записи буфера в порядке накопления. */
static void printBuffer(const Event buffer[], int count)
{
    int i;

    for (i = 0; i < count; ++i) {
        printf("  %02d:%02d узел=%d запросы=%d ошибки=%d\n",
               buffer[i].h, buffer[i].m, buffer[i].node,
               buffer[i].requests, buffer[i].errors);
    }
}

int main(int argc, char *argv[])
{
    const char *inputPath = (argc > 1) ? argv[1] : "input.txt";
    FILE *in = fopen(inputPath, "r");
    Event ev;
    Event buffer[MAX_EVENTS];
    Event archiveBuffer[MAX_EVENTS];
    int count = 0;
    int duplicatesRemoved;
    int uniqueCount;
    int status;
    int lineNumber = 0;
    int accepted = 0;
    int skipped = 0;

    setlocale(LC_ALL, "ru_RU.UTF-8");

    if (in == NULL) {
        fprintf(stderr, "Не удалось открыть входной файл '%s'.\n", inputPath);
        return 1;
    }

    printf("Чтение событий из файла '%s'\n", inputPath);

    while ((status = readEvent(in, &ev)) != 0) {
        ++lineNumber;

        if (status == 1) {
            ++accepted;
            printf("Строка %d: принято | час=%d минута=%d узел=%d запросы=%d ошибки=%d\n",
                   lineNumber, ev.h, ev.m, ev.node, ev.requests, ev.errors);

            if (count < MAX_EVENTS) {
                int elapsed;
                int byTime;
                int byFill;

                buffer[count++] = ev;

                if (shouldArchive(buffer, count, MAX_EVENTS)) {
                    elapsed = (buffer[count - 1].h * 60 + buffer[count - 1].m)
                            - (buffer[0].h * 60 + buffer[0].m);
                    if (elapsed < 0) {
                        elapsed += 24 * 60;
                    }

                    byTime = elapsed >= 60;
                    byFill = count * 10 >= MAX_EVENTS * 9;

                    printf("Регламент архивации сработал (%s). Исходных записей в буфере: %d\n",
                           (byTime && byFill) ? "по времени и по заполнению" :
                           byTime ? "по времени" : "по заполнению", count);
                    uniqueCount = filterDuplicates(buffer, count, archiveBuffer, &duplicatesRemoved);
                    printf("Найдено дубликатов: %d. Уникальных записей: %d\n",
                           duplicatesRemoved, uniqueCount);
                    printf("Очищенный список archiveBuffer:\n");
                    printBuffer(archiveBuffer, uniqueCount);
                    count = 0;
                }
            }
        } else if (ferror(in)) {
            fprintf(stderr, "Ошибка чтения входного файла на строке %d.\n", lineNumber);
            fclose(in);
            return 1;
        } else {
            ++skipped;
            printf("Строка %d: пропущена (неверный формат или значение вне допустимого диапазона)\n",
                   lineNumber);
        }
    }

    if (count > 0) {
        printf("Завершающий неполный буфер. Исходных записей в буфере: %d\n", count);
        uniqueCount = filterDuplicates(buffer, count, archiveBuffer, &duplicatesRemoved);
        printf("Найдено дубликатов: %d. Уникальных записей: %d\n",
               duplicatesRemoved, uniqueCount);
        printf("Очищенный список archiveBuffer:\n");
        printBuffer(archiveBuffer, uniqueCount);
        count = 0;
    }

    fclose(in);

    printf("Итог: принято=%d, пропущено=%d, всего=%d\n",
           accepted, skipped, lineNumber);
    return 0;
}
