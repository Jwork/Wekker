#ifndef CALENDAR_MANAGER_H
#define CALENDAR_MANAGER_H

#include <Arduino.h>
#include <time.h>

struct CalendarEvent {
  String summary;
  String calendarName;
  bool isAllDay;
  time_t startTimestamp;
};

class CalendarManager {
public:
    static const int MAX_CAL_EVENTS = 100;
    CalendarEvent* events;
    int eventCount;
    bool hasSyncError;

    CalendarManager();
    void init();
    void fetchAll(bool showProgress = false);
    void syncCalendar(bool showProgress = false);
    String getRelativeDateLabel(time_t event_ts);
    
private:
    bool fetchICalFeed(const String& url, const String& fallbackName);
    time_t parseICalDateTime(const String& dtString);
    time_t calculateNextOccurrence(time_t start, const String& rrule, time_t now);
    String formatTimestamp(time_t ts);
    void addEvent(String summary, String calName, bool isAllDay, time_t start);
};

extern CalendarManager CalManager;

#endif
