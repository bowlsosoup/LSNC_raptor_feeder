// Returns one line per timed event today that has button numbers in its description:
//   <startEpochSec>;<endEpochSec>;<buttons>
// <buttons> = the numbers 1-4 found in the description, comma separated, e.g. "2" or "1,3".
// Times are epoch seconds, so the Arduino can compare them with its NTP clock directly,
// without parsing dates or caring about time zones.
function doGet(e) {
  // update calendarName to calendar id
  const calendarName = 'baimi200224@gmail.com';
  const calendars = CalendarApp.getCalendarsByName(calendarName);

  // getCalendarsByName returns an empty array (not undefined) when nothing matches
  if (!calendars || calendars.length === 0) {
    Logger.log('No data');
    return ContentService.createTextOutput('ERROR: no access to calendar ' + calendarName);
  }

  const events = calendars[0].getEventsForDay(new Date());
  const lines = [];
  for (const ev of events) {
    if (ev.isAllDayEvent()) continue;   // all-day events would fire at midnight

    // descriptions can contain HTML (e.g. "<p>2</p>"), so strip tags before looking for numbers
    const desc = (ev.getDescription() || '').replace(/<[^>]*>/g, ' ');
    const buttons = (desc.match(/\d+/g) || [])
      .map(Number)
      .filter(n => n >= 1 && n <= 4);
    if (buttons.length === 0) continue;

    const start = Math.floor(ev.getStartTime().getTime() / 1000);
    const end = Math.floor(ev.getEndTime().getTime() / 1000);
    lines.push(start + ';' + end + ';' + [...new Set(buttons)].join(','));
  }
  return ContentService.createTextOutput(lines.join('\n'));
}
