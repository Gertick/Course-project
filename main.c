#include <stdio.h>
#include <locale.h>

#define LINE_BUFFER_SIZE 256
#define MAX_EVENTS 10

typedef struct {
    int h;
    int m;
    int node;
    int requests;
    int errors;
} Event;

int readEvent(FILE* in, Event* ev);
int shouldArchive(const Event buffer[], int count, int maxEvents);
int isDuplicate(Event a, Event b);
int filterDuplicates(const Event source[], int count, Event destination[], int* duplicatesRemoved);
int writeArchive(FILE* out, const Event archive[], int count, int periodNumber);
static void printBuffer(const Event buffer[], int count);

int main(void)
{
    setlocale(LC_ALL, "ru_RU.UTF-8");

    const char* inputPath = "input.txt";
    const char* outputPath = "archive.txt";
    FILE* in = fopen(inputPath, "r");
    FILE* out;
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
    int archivePeriods = 0;
    int totalDuplicates = 0;
    int totalWritten = 0;

    if (in == NULL) 
    {
        fprintf(stderr, "Не удалось открыть входной файл '%s'.\n", inputPath);
        return 1;
    }

    out = fopen(outputPath, "w");
    if (out == NULL) 
    {
        fprintf(stderr, "Не удалось открыть выходной файл '%s'.\n", outputPath);
        fclose(in);
        return 1;
    }

    printf("Чтение событий из файла '%s'\n", inputPath);

    while ((status = readEvent(in, &ev)) != 0) 
    {
        ++lineNumber;

        if (status == 1) 
        {
            ++accepted;
            printf("Строка %d: принято | час=%d минута=%d узел=%d запросы=%d ошибки=%d\n", lineNumber, ev.h, ev.m, ev.node, ev.requests, ev.errors);

            if (count < MAX_EVENTS) 
            {
                int elapsed;
                int byTime;
                int byFill;

                buffer[count++] = ev;

                if (shouldArchive(buffer, count, MAX_EVENTS)) 
                {
                    elapsed = (buffer[count - 1].h * 60 + buffer[count - 1].m) - (buffer[0].h * 60 + buffer[0].m);
                    if (elapsed < 0) 
                    {
                        elapsed += 24 * 60;
                    }

                    byTime = elapsed >= 60;
                    byFill = count * 10 >= MAX_EVENTS * 9;

                    ++archivePeriods;

                    printf("Регламент архивации сработал (%s). Исходных записей в буфере: %d\n", (byTime && byFill) ? "по времени и по заполнению" : byTime ? "по времени" : "по заполнению", count);
                    uniqueCount = filterDuplicates(buffer, count, archiveBuffer, &duplicatesRemoved);
                    totalDuplicates += duplicatesRemoved;

                    printf("Найдено дубликатов: %d. Уникальных записей: %d\n", duplicatesRemoved, uniqueCount);
                    printf("Очищенный список archiveBuffer:\n");
                    printBuffer(archiveBuffer, uniqueCount);

                    totalWritten += writeArchive(out, archiveBuffer, uniqueCount, archivePeriods);
                    printf("Период архивации #%d записан в файл '%s'. Записано записей: %d\n", archivePeriods, outputPath, uniqueCount);
                    count = 0;
                }
            }
        }
        else 
        {
            ++skipped;
            printf("Строка %d: пропущена (неверный формат или значение вне допустимого диапазона)\n", lineNumber);
        }
    }

    if (count > 0) 
    {
        ++archivePeriods;

        printf("Завершающий неполный буфер. Исходных записей в буфере: %d\n", count);
        uniqueCount = filterDuplicates(buffer, count, archiveBuffer, &duplicatesRemoved);
        totalDuplicates += duplicatesRemoved;

        printf("Найдено дубликатов: %d. Уникальных записей: %d\n", duplicatesRemoved, uniqueCount);
        printf("Очищенный список archiveBuffer:\n");
        printBuffer(archiveBuffer, uniqueCount);

        totalWritten += writeArchive(out, archiveBuffer, uniqueCount, archivePeriods);
        printf("Период архивации #%d записан в файл '%s'. Записано записей: %d\n", archivePeriods, outputPath, uniqueCount);
        count = 0;
    }

    fclose(in);
    fclose(out);

    printf("Итоговая статистика:\n");
    printf("  Всего строк прочитано: %d\n", lineNumber);
    printf("  Корректных событий принято: %d\n", accepted);
    printf("  Некорректных строк пропущено: %d\n", skipped);
    printf("  Сформировано архивных периодов: %d\n", archivePeriods);
    printf("  Отброшено дубликатов: %d\n", totalDuplicates);
    printf("  Записано уникальных записей в архив '%s': %d\n", outputPath, totalWritten);
    return 0;
}

int readEvent(FILE *in, Event *ev)
{
    char line[LINE_BUFFER_SIZE];
    Event parsed;
    int fields;

    if (in == NULL || ev == NULL) 
    {
        return -1;
    }

    if (fgets(line, sizeof line, in) == NULL) 
    {
        return 0;
    }

    fields = sscanf(line, "%d:%d %d %d %d", &parsed.h, &parsed.m, &parsed.node, &parsed.requests, &parsed.errors);
    if (fields != 5) 
    {
        return -1;
    }

    if (parsed.h < 0 || parsed.h > 23 || parsed.m < 0 || parsed.m > 59 || parsed.node < 0 || parsed.requests < 0 || parsed.errors < 0) 
    {
        return -1;
    }

    *ev = parsed;
    return 1;
}

int shouldArchive(const Event buffer[], int count, int maxEvents)
{
    int first;
    int last;
    int elapsed;

    if (count == 0) 
    {
        return 0;
    }

    first = buffer[0].h * 60 + buffer[0].m;
    last = buffer[count - 1].h * 60 + buffer[count - 1].m;

    elapsed = last - first;
    if (elapsed < 0) 
    {
        elapsed += 24 * 60;
    }

    if (elapsed >= 60) 
    {
        return 1;
    }

    if (count * 10 >= maxEvents * 9) 
    {
        return 1;
    }

    return 0;
}

int isDuplicate(Event a, Event b)
{
    return a.node == b.node && a.requests == b.requests;
}

int filterDuplicates(const Event source[], int count, Event destination[], int *duplicatesRemoved)
{
    int uniqueCount = 0;
    int removed = 0;
    int i;
    int j;

    for (i = 0; i < count; ++i) 
    {
        int duplicate = 0;

        for (j = 0; j < uniqueCount; ++j) 
        {
            if (isDuplicate(source[i], destination[j])) 
            {
                duplicate = 1;
                break;
            }
        }

        if (duplicate) 
        {
            ++removed;
        } else 
        {
            destination[uniqueCount++] = source[i];
        }
    }

    if (duplicatesRemoved != NULL) 
    {
        *duplicatesRemoved = removed;
    }

    return uniqueCount;
}

int writeArchive(FILE *out, const Event archive[], int count, int periodNumber)
{
    int i;

    if (out == NULL || archive == NULL || count <= 0) 
    {
        return 0;
    }

    fprintf(out, "--- Период архивации #%d (записей: %d) ---\n", periodNumber, count);

    for (i = 0; i < count; ++i) 
    {
        fprintf(out, "%02d:%02d узел=%d запросы=%d ошибки=%d\n", archive[i].h, archive[i].m, archive[i].node, archive[i].requests, archive[i].errors);
    }

    return count;
}

static void printBuffer(const Event buffer[], int count)
{
    int i;

    for (i = 0; i < count; ++i) 
    {
        printf("  %02d:%02d узел=%d запросы=%d ошибки=%d\n", buffer[i].h, buffer[i].m, buffer[i].node, buffer[i].requests, buffer[i].errors);
    }
}
