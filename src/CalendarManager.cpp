#include "CalendarManager.h"
#include "Settings.h"
#include "Config.h"
#include "DisplayDriver.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <new>

CalendarManager CalManager;

CalendarManager::CalendarManager() {
    events = nullptr;
    eventCount = 0;
    hasSyncError = false;
}

void CalendarManager::init() {
    if(psramFound()){
        Serial.printf("PSRAM Found! Total: %d bytes, Free: %d bytes\n", ESP.getPsramSize(), ESP.getFreePsram());
        events = (CalendarEvent*)ps_malloc(MAX_CAL_EVENTS * sizeof(CalendarEvent));
    } else {
        Serial.println("No PSRAM found - using regular RAM for events");
        events = (CalendarEvent*)malloc(MAX_CAL_EVENTS * sizeof(CalendarEvent));
    }
    
    if(!events) {
        Serial.println("FATAL: Cannot allocate event buffer!");
        ESP.restart();
    }
    
    // Initialize objects
    for (int i = 0; i < MAX_CAL_EVENTS; i++) {
        new (&events[i]) CalendarEvent();
    }
}

String CalendarManager::formatTimestamp(time_t ts) {
  struct tm *tm_info = localtime(&ts);
  char buffer[25];
  strftime(buffer, 25, "%Y-%m-%d %H:%M:%S", tm_info);
  return String(buffer);
}

time_t CalendarManager::parseICalDateTime(const String& dtString) {
  struct tm tm = {0};
  const char* str = dtString.c_str();
  
  bool isUTC = (dtString.indexOf('Z') != -1);
  
  if (dtString.length() >= 8) {
    char buf[5];
    buf[0] = str[0]; buf[1] = str[1]; buf[2] = str[2]; buf[3] = str[3]; buf[4] = 0;
    tm.tm_year = atoi(buf) - 1900;
    buf[0] = str[4]; buf[1] = str[5]; buf[2] = 0;
    tm.tm_mon = atoi(buf) - 1;
    buf[0] = str[6]; buf[1] = str[7]; buf[2] = 0;
    tm.tm_mday = atoi(buf);
  }
  
  int tIndex = dtString.indexOf('T');
  if (tIndex != -1 && dtString.length() >= tIndex + 7) {
    char buf[3];
    const char* tStr = str + tIndex + 1;
    buf[0] = tStr[0]; buf[1] = tStr[1]; buf[2] = 0;
    tm.tm_hour = atoi(buf);
    buf[0] = tStr[2]; buf[1] = tStr[3]; buf[2] = 0;
    tm.tm_min = atoi(buf);
    buf[0] = tStr[4]; buf[1] = tStr[5]; buf[2] = 0;
    tm.tm_sec = atoi(buf);
  }
  
  tm.tm_isdst = -1;
  time_t result = mktime(&tm);

  if (isUTC) {
    // mktime() treated the UTC fields as local time, so result is off by the TZ offset.
    // Correct by computing the offset: mktime(local_now) - mktime(utc_now).
    // This gives the seconds-east offset at the current moment (correct for events
    // within the displayed window which spans at most a few weeks).
    time_t now_t = time(nullptr);
    struct tm ltm = {}, utm = {};
    localtime_r(&now_t, &ltm);
    gmtime_r(&now_t, &utm);
    ltm.tm_isdst = -1;
    utm.tm_isdst = -1;
    int32_t tzOffset = (int32_t)(mktime(&ltm) - mktime(&utm));
    result += tzOffset;
  }

  return result;
}

time_t CalendarManager::calculateNextOccurrence(time_t start, const String& rrule, time_t now) {
  return start;
}

void CalendarManager::syncCalendar(bool showProgress) {
  Serial.println("--- Heavy Sync (Calendar) ---");
  unsigned long startSync = millis();
  
  hasSyncError = false;
  
  if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi lost, reconnecting...");
      if (showProgress) Display.updateBootStatus("Reconnecting WiFi...");
      WiFi.reconnect();
      unsigned long start = millis();
      while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) {
          delay(100);
      }
  }

  if (WiFi.status() == WL_CONNECTED) {
      
      Serial.println("WiFi Connected.");
      if (showProgress) Display.updateBootStatus("Fetching Calendars...");
      
      fetchAll(showProgress);
      
  } else {
      Serial.println("WiFi Failed. Set Offline Mode.");
      hasSyncError = true;
      if (showProgress) {
          Display.updateBootStatus("WiFi Failed! Skipping...");
          delay(2000);
      }
  }
  Serial.printf("Calendar Sync completed in %lu ms\n", millis() - startSync);
}

void CalendarManager::addEvent(String summary, String calName, bool isAllDay, time_t start) {
    if (eventCount < MAX_CAL_EVENTS) {
      CalendarEvent event;
      event.summary = summary;
      event.calendarName = calName;
      event.isAllDay = isAllDay;
      event.startTimestamp = start;
      events[eventCount++] = event;
    } else {
      int furthestEventIdx = -1;
      time_t furthestTime = 0;
      for (int i = 0; i < MAX_CAL_EVENTS; i++) {
        if (events[i].startTimestamp > furthestTime) {
          furthestTime = events[i].startTimestamp;
          furthestEventIdx = i;
        }
      }
      if (furthestEventIdx != -1 && start < furthestTime) {
        events[furthestEventIdx].summary = summary;
        events[furthestEventIdx].calendarName = calName;
        events[furthestEventIdx].isAllDay = isAllDay;
        events[furthestEventIdx].startTimestamp = start;
      }
    }
}

bool CalendarManager::fetchICalFeed(const String& url, const String& fallbackName) {
  if (url.length() == 0) return false;
  
  Serial.print("Fetching iCal from: ");
  Serial.println(fallbackName);
  
  WiFiClientSecure client;
  client.setInsecure();
  
  HTTPClient https;
  
  if (!https.begin(client, url)) {
      Serial.println("HTTPS Begin failed");
      return false;
  }

  https.setTimeout(15000);
  https.addHeader("User-Agent", "ESP32-Calendar-Clock");
  
  int httpCode = https.GET();
  
  if (httpCode > 0) {
    if (httpCode == HTTP_CODE_OK) {
      int payloadSize = https.getSize();
      if (payloadSize > 1048576) {
        Serial.printf("Calendar too large: %d bytes\n", payloadSize);
        https.end();
        return false;
      }
      
      int bufferSize = (payloadSize > 0) ? payloadSize + 1 : 1048576; 
      Serial.printf("Allocating %d bytes for download...\n", bufferSize);
      
      char* payloadBuffer = nullptr;
      if (psramFound()) {
        payloadBuffer = (char*)ps_malloc(bufferSize);
      } else {
        bufferSize = (payloadSize > 0) ? payloadSize + 1 : 32000;
        payloadBuffer = (char*)malloc(bufferSize);
      }

      if (!payloadBuffer) {
        Serial.println("Failed to allocate memory for calendar");
        https.end();
        return false;
      }
      
      WiFiClient* stream = https.getStreamPtr();
      int totalRead = 0;
      unsigned long timeoutStart = millis();
      
      while(https.connected() && (payloadSize == -1 || totalRead < payloadSize)) {
        size_t size = stream->available();
        if(size) {
          if (totalRead + size >= bufferSize) break;
          int c = stream->readBytes(payloadBuffer + totalRead, size);
          totalRead += c;
          timeoutStart = millis();
        } else {
          delay(10);
          if (millis() - timeoutStart > 5000) break;
        }
        if (payloadSize != -1 && totalRead >= payloadSize) break;
      }
      payloadBuffer[totalRead] = '\0';
      
      String payload = String(payloadBuffer);
      free(payloadBuffer);
      
      Serial.println("iCal data received (" + String(payload.length()) + " bytes)");
      
      if (payload.length() == 0) {
          https.end();
          return false;
      }

      payload.replace("\r\n ", "");
      payload.replace("\n ", "");
      payload.replace("\r\n\t", "");
      payload.replace("\n\t", "");
      
      String calName = fallbackName;
      if (fallbackName.startsWith("Cal ")) {
        int calNameIdx = payload.indexOf("X-WR-CALNAME:");
        if (calNameIdx != -1) {
          int calNameEnd = payload.indexOf('\n', calNameIdx);
          if (calNameEnd != -1) {
            calName = payload.substring(calNameIdx + 13, calNameEnd);
            calName.trim();
            calName.replace("\n", " ");
            calName.replace("\\,", ",");
          }
        }
      }
      
      time_t now;
      time(&now);
      // If clock isn't synced yet (before year 2020), accept all events rather than
      // filtering against a bogus epoch window.
      bool timeValid = (now > 1577836800UL); // Jan 1 2020
      time_t windowStart = timeValid ? now - 7200          : 0;
      time_t windowEnd   = timeValid ? now + (30 * 24 * 3600) : 0x7FFFFFFFL;
      
      int eventStart = 0;
      while ((eventStart = payload.indexOf("BEGIN:VEVENT", eventStart)) != -1) {
        yield(); 
        int eventEnd = payload.indexOf("END:VEVENT", eventStart);
        if (eventEnd == -1) break;
        
        String eventBlock = payload.substring(eventStart, eventEnd);
        
        int summaryIdx = eventBlock.indexOf("SUMMARY:");
        String summary = "";
        if (summaryIdx != -1) {
          int summaryEnd = eventBlock.indexOf('\n', summaryIdx);
          if (summaryEnd == -1) summaryEnd = eventBlock.length();
          if (summaryEnd > summaryIdx + 8) {
            summary = eventBlock.substring(summaryIdx + 8, summaryEnd);
            summary.trim();
            summary.replace("\n", " ");
            summary.replace("\\,", ",");
          }
        }
        
        if (summary.length() == 0) {
          eventStart = eventEnd;
          continue;
        }
        
        int dtstartIdx = eventBlock.indexOf("DTSTART");
        time_t startTime = 0;
        bool isAllDay = false;
        
        if (dtstartIdx != -1) {
          int colonIdx = eventBlock.indexOf(':', dtstartIdx);
          if (colonIdx != -1) {
            int valueIdx = eventBlock.indexOf("VALUE=DATE", dtstartIdx);
            if (valueIdx != -1 && valueIdx < colonIdx) isAllDay = true;
            
            int dateEnd = eventBlock.indexOf('\n', colonIdx);
            if (dateEnd == -1) dateEnd = eventBlock.length();
            
            if (dateEnd > colonIdx + 1) {
              String dateStr = eventBlock.substring(colonIdx + 1, dateEnd);
              dateStr.trim();
              if (dateStr.length() > 0) startTime = parseICalDateTime(dateStr);
            }
          }
        }
        
        if (startTime == 0) {
          eventStart = eventEnd;
          continue;
        }
        
        int rruleIdx = eventBlock.indexOf("RRULE:");
        if (rruleIdx == -1) {
            if (startTime >= windowStart && startTime <= windowEnd) {
                addEvent(summary, calName, isAllDay, startTime);
            }
        } else {
            int rruleEnd = eventBlock.indexOf('\n', rruleIdx);
            if (rruleEnd == -1) rruleEnd = eventBlock.length();
            String rrule = eventBlock.substring(rruleIdx, rruleEnd);
            rrule.trim();
            
            int freqIdx = rrule.indexOf("FREQ=");
            String freq = "";
            if (freqIdx != -1) {
                int endIdx = rrule.indexOf(';', freqIdx);
                if (endIdx == -1) endIdx = rrule.length();
                freq = rrule.substring(freqIdx + 5, endIdx);
            }
            
            int interval = 1;
            int intervalIdx = rrule.indexOf("INTERVAL=");
            if (intervalIdx != -1) {
                int intEndIdx = rrule.indexOf(';', intervalIdx);
                if (intEndIdx == -1) intEndIdx = rrule.length();
                interval = rrule.substring(intervalIdx + 9, intEndIdx).toInt();
                if (interval < 1) interval = 1;
            }
            
            String byday = "";
            int bydayIdx = rrule.indexOf("BYDAY=");
            if (bydayIdx != -1) {
                int endIdx = rrule.indexOf(';', bydayIdx);
                if (endIdx == -1) endIdx = rrule.length();
                byday = rrule.substring(bydayIdx + 6, endIdx);
            }
            
            time_t until = 0;
            int untilIdx = rrule.indexOf("UNTIL=");
            if (untilIdx != -1) {
                 int untilEnd = rrule.indexOf(';', untilIdx);
                 if (untilEnd == -1) untilEnd = rrule.length();
                 String untilStr = rrule.substring(untilIdx + 6, untilEnd);
                 until = parseICalDateTime(untilStr);
            }

            int count = -1;
            int countIdx = rrule.indexOf("COUNT=");
            if (countIdx != -1) {
                int countEnd = rrule.indexOf(';', countIdx);
                if (countEnd == -1) countEnd = rrule.length();
                count = rrule.substring(countIdx + 6, countEnd).toInt();
            }
            
            time_t next = startTime;
            int occurrences = 0;
            int max_iterations = 20000;
            
            while (next <= windowEnd && max_iterations-- > 0) {
                if (until > 0 && next > until) break;
                
                time_t current_occurrence = next; 
                
                if (freq == "DAILY") {
                    if (next >= windowStart) {
                        addEvent(summary, calName, isAllDay, next);
                        occurrences++;
                    }
                    if (count != -1 && occurrences >= count) break;
                    
                    struct tm tm_val = *localtime(&next);
                    tm_val.tm_isdst = -1;
                    tm_val.tm_mday += interval;
                    next = mktime(&tm_val);
                }
                else if (freq == "WEEKLY") {
                    if (byday.length() > 0) {
                        struct tm current_tm = *localtime(&next);
                        int wday = current_tm.tm_wday; 
                        int back_to_mon = (wday == 0) ? 6 : (wday - 1);
                        time_t week_start_time = next - (back_to_mon * 86400);
                        
                        for (int d = 0; d < 7; d++) {
                            time_t candidate = week_start_time + (d * 86400);
                            if (candidate < startTime) continue; 
                            if (candidate > windowEnd) break;
                            if (until > 0 && candidate > until) break;
                            
                            struct tm cand_tm = *localtime(&candidate);
                            const char* days[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
                            if (byday.indexOf(days[cand_tm.tm_wday]) != -1) {
                                if (candidate >= windowStart) {
                                    addEvent(summary, calName, isAllDay, candidate);
                                    occurrences++; 
                                }
                                if (count != -1 && occurrences >= count) break;
                            }
                        }
                        if (count != -1 && occurrences >= count) break;
                        
                        struct tm tm_val = *localtime(&next);
                        tm_val.tm_isdst = -1;
                        tm_val.tm_mday += (7 * interval);
                        next = mktime(&tm_val);
                        
                    } else {
                        if (next >= windowStart) {
                            addEvent(summary, calName, isAllDay, next);
                            occurrences++;
                        }
                        if (count != -1 && occurrences >= count) break;
                        
                        struct tm tm_val = *localtime(&next);
                        tm_val.tm_isdst = -1;
                        tm_val.tm_mday += (7 * interval);
                        next = mktime(&tm_val);
                    }
                }
                else if (freq == "MONTHLY") {
                    if (next >= windowStart) {
                        addEvent(summary, calName, isAllDay, next);
                        occurrences++;
                    }
                    if (count != -1 && occurrences >= count) break;
                    
                    struct tm tm_val = *localtime(&next);
                    tm_val.tm_isdst = -1;
                    tm_val.tm_mon += interval;
                    next = mktime(&tm_val);
                }
                else if (freq == "YEARLY") {
                    if (next >= windowStart) {
                        addEvent(summary, calName, isAllDay, next);
                        occurrences++;
                    }
                    if (count != -1 && occurrences >= count) break;
                    
                    struct tm tm_val = *localtime(&next);
                    tm_val.tm_isdst = -1;
                    tm_val.tm_year += interval;
                    next = mktime(&tm_val);
                } else {
                    break; 
                }
                
                if (next <= current_occurrence) break; 
            }
        }
        eventStart = eventEnd;
      }
      https.end();
      return true;
    } else {
        Serial.printf("HTTP Error: %d\n", httpCode);
        https.end();
        return false;
    }
  } else {
      Serial.printf("HTTP Connect Failed: %s\n", https.errorToString(httpCode).c_str());
      https.end();
      return false;
  }
}

void CalendarManager::fetchAll(bool showProgress) {
  Serial.println("=== Fetching Calendars ===");
  eventCount = 0;
  
  for (int i = 0; i < 3; i++) {
      if (SystemSettings.calendarURLs[i].length() > 0) {
          String name = SystemSettings.calendarNames[i].length() > 0 ? SystemSettings.calendarNames[i] : "Cal " + String(i + 1);
          
          bool success = false;
          for (int attempt = 0; attempt < 2; attempt++) {
              if (showProgress && attempt == 0) Display.updateBootStatus("Downloading " + name + "...");
              if (showProgress && attempt == 1) Display.updateBootStatus("Retry " + name + "...");
              
              if (fetchICalFeed(SystemSettings.calendarURLs[i], name)) {
                  success = true;
                  break;
              } else {
                  if (attempt == 0) delay(5000); 
              }
          }
          
          if (!success) {
              hasSyncError = true;
              if (showProgress) {
                  Display.updateBootStatus("Failed: " + name);
                  delay(2000);
              }
          }
      }
  }
  
  if (showProgress) Display.updateBootStatus("Sorting Events...");
  
  // Sort
  for (int i = 0; i < eventCount - 1; i++) {
    for (int j = i + 1; j < eventCount; j++) {
      if (events[j].startTimestamp < events[i].startTimestamp) {
        CalendarEvent temp = events[i];
        events[i] = events[j];
        events[j] = temp;
      }
    }
  }

  // Deduplicate
  int uniqueCount = 0;
  for (int i = 0; i < eventCount; i++) {
    bool isDuplicate = false;
    for (int j = 0; j < uniqueCount; j++) {
      if (events[i].summary == events[j].summary && 
          events[i].startTimestamp == events[j].startTimestamp) {
        isDuplicate = true;
        break;
      }
    }
    if (!isDuplicate) {
      if (uniqueCount != i) events[uniqueCount] = events[i];
      uniqueCount++;
    }
  }
  eventCount = uniqueCount;
  
  Serial.printf("Total events: %d\n", eventCount);
}

String CalendarManager::getRelativeDateLabel(time_t event_ts) {
    time_t now;
    time(&now);

    // To prevent issues with DST, we should compare dates at midnight
    struct tm tm_now, tm_event;
    localtime_r(&now, &tm_now);
    localtime_r(&event_ts, &tm_event);

    tm_now.tm_hour = 0; tm_now.tm_min = 0; tm_now.tm_sec = 0;
    tm_event.tm_hour = 0; tm_event.tm_min = 0; tm_event.tm_sec = 0;

    time_t today_start = mktime(&tm_now);
    time_t event_start = mktime(&tm_event);
    
    // Calculate the difference in days
    int days_diff = difftime(event_start, today_start) / (24 * 3600);

    if (days_diff < 0) {
        return "Past";
    } else if (days_diff == 0) {
        return "Today";
    } else if (days_diff == 1) {
        return "Tomorrow";
    } else if (days_diff <= 7) {
        return "In " + String(days_diff) + " days";
    } else if (days_diff <= 14) {
        return "Next week";
    } else if (days_diff <= 30) {
        return "In " + String(days_diff / 7) + " weeks";
    } else {
        return "In " + String(days_diff) + " days";
    }
}