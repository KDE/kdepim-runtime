/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "grapheventhandler.h"

#include "graph_debug.h"

#include <KCalendarCore/Attendee>
#include <KCalendarCore/Person>
#include <KCalendarCore/Recurrence>

#include <QBitArray>
#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QJsonArray>

using namespace KCalendarCore;

namespace
{
const QString kGraphDateTimeFormat = QStringLiteral("yyyy-MM-ddTHH:mm:ss.0000000");

// Windows name of an IANA zone. Ids that are older than CLDR's table ("Europe/Kiev",
// "US/Eastern", "Asia/Calcutta") have none: take the name of the zone they are an
// alias of, else of a zone with the same rules for the next years.
[[nodiscard]] QByteArray windowsIdFor(const QTimeZone &zone)
{
    static QHash<QByteArray, QByteArray> cache;
    const QByteArray id = zone.id();
    const auto cached = cache.constFind(id);
    if (cached != cache.constEnd()) {
        return cached.value();
    }
    QByteArray windowsId = QTimeZone::ianaIdToWindowsId(id);
    if (windowsId.isEmpty()) {
        const QList<QByteArray> all = QTimeZone::availableTimeZoneIds();
        for (const QByteArray &candidate : all) {
            const QByteArray candidateWindowsId = QTimeZone::ianaIdToWindowsId(candidate);
            if (!candidateWindowsId.isEmpty() && candidate != id && QTimeZone(candidate).hasAlternativeName(id)) {
                windowsId = candidateWindowsId;
                break;
            }
        }
    }
    if (windowsId.isEmpty()) {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        const auto rules = [&now](const QTimeZone &z) {
            QList<std::pair<qint64, int>> list;
            const auto transitions = z.transitions(now, now.addYears(3));
            list.reserve(transitions.size());
            for (const auto &t : transitions) {
                list.append({t.atUtc.toSecsSinceEpoch(), t.offsetFromUtc});
            }
            return list;
        };
        const auto own = rules(zone);
        const QList<QByteArray> candidates = QTimeZone::availableTimeZoneIds(zone.standardTimeOffset(now));
        for (const QByteArray &candidate : candidates) {
            const QByteArray candidateWindowsId = QTimeZone::ianaIdToWindowsId(candidate);
            const QTimeZone candidateZone(candidate);
            if (!candidateWindowsId.isEmpty() && candidateZone.offsetFromUtc(now) == zone.offsetFromUtc(now) && rules(candidateZone) == own) {
                windowsId = candidateWindowsId;
                break;
            }
        }
    }
    cache.insert(id, windowsId);
    return windowsId;
}

// Zone name Graph accepts for a zone: "UTC" or a Windows name, which every Exchange
// version understands. Empty if the zone has no Windows equivalent.
[[nodiscard]] QString timeZoneToGraph(const QTimeZone &zone)
{
    if (zone.timeSpec() == Qt::UTC || zone.id() == "UTC") {
        return QStringLiteral("UTC");
    }
    return QString::fromLatin1(windowsIdFor(zone));
}

// The zone a timed incidence is written in: its own when Graph has a name for it (so
// a series keeps its wall-clock time across daylight-saving changes), else UTC.
[[nodiscard]] QTimeZone writableZone(const QDateTime &dt)
{
    QTimeZone zone = dt.timeRepresentation();
    if (zone.timeSpec() == Qt::LocalTime) {
        zone = QTimeZone::systemTimeZone();
    }
    if (zone.timeSpec() == Qt::TimeZone && !timeZoneToGraph(zone).isEmpty()) {
        return zone;
    }
    return QTimeZone::utc();
}

// All-day events carry a bare date: midnight, written as UTC like Outlook does.
[[nodiscard]] QJsonObject toAllDayDateTime(const QDate &date)
{
    QJsonObject o;
    o.insert(QStringLiteral("dateTime"), QString(date.toString(Qt::ISODate) + QLatin1String("T00:00:00.0000000")));
    o.insert(QStringLiteral("timeZone"), QStringLiteral("UTC"));
    return o;
}

// The zone a timed event lives in. Graph returns UTC instants; a series is expanded in
// its recurrenceTimeZone, a single event belongs to the zone it was created in.
[[nodiscard]] QTimeZone eventZone(const QJsonObject &json, const QDateTime &instant)
{
    const QJsonObject recurrence = json.value(QLatin1String("recurrence")).toObject();
    const bool recurs = !recurrence.isEmpty();
    if (recurs) {
        const QTimeZone zone =
            GraphEventHandler::timeZoneFromGraph(recurrence.value(QLatin1String("range")).toObject().value(QLatin1String("recurrenceTimeZone")).toString());
        if (zone.isValid()) {
            return zone;
        }
    }
    const QTimeZone zone = GraphEventHandler::timeZoneFromGraph(json.value(QLatin1String("originalStartTimeZone")).toString());
    if (zone.isValid()) {
        return zone;
    }
    // Custom zones ("tzone://Microsoft/Custom") have no id. A series anchored to UTC
    // would drift at daylight-saving changes, so the local zone is the better guess.
    return recurs ? QTimeZone::systemTimeZone() : instant.timeRepresentation();
}

} // namespace

namespace GraphEventHandler
{
QTimeZone timeZoneFromGraph(const QString &name)
{
    if (name.isEmpty()) {
        return {};
    }
    if (name == QLatin1String("UTC") || name == QLatin1String("tzone://Microsoft/Utc")) {
        return QTimeZone::utc();
    }
    // Graph mixes IANA ids ("Europe/Berlin") and Windows names ("W. Europe Standard
    // Time"), even within one event; QTimeZone only knows the former directly.
    const QByteArray id = name.toUtf8();
    if (QTimeZone::isTimeZoneIdAvailable(id)) {
        return QTimeZone(id);
    }
    const QByteArray iana = QTimeZone::windowsIdToDefaultIanaId(id);
    if (!iana.isEmpty()) {
        return QTimeZone(iana);
    }
    return {};
}

QDateTime parseDateTimeTimeZone(const QJsonObject &dtz)
{
    QString raw = dtz.value(QLatin1String("dateTime")).toString();
    if (raw.isEmpty()) {
        return {};
    }
    // Graph uses 7 fractional digits; QDateTime::fromString(Qt::ISODateWithMs) wants <=3.
    const int dot = raw.indexOf(QLatin1Char('.'));
    if (dot >= 0) {
        raw = raw.left(dot);
    }
    QDateTime dt = QDateTime::fromString(raw, QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
    if (!dt.isValid()) {
        return {};
    }
    // The timestamp is the wall-clock time in the named zone.
    const QString tz = dtz.value(QLatin1String("timeZone")).toString();
    QTimeZone zone = tz.isEmpty() ? QTimeZone::utc() : timeZoneFromGraph(tz);
    if (!zone.isValid()) {
        qCWarning(GRAPH_LOG) << "unknown time zone" << tz << "- reading" << raw << "as UTC";
        zone = QTimeZone::utc();
    }
    dt.setTimeZone(zone);
    return dt;
}

QJsonObject toDateTimeTimeZone(const QDateTime &dt)
{
    const QTimeZone zone = writableZone(dt);
    QJsonObject o;
    o.insert(QStringLiteral("dateTime"), dt.toTimeZone(zone).toString(kGraphDateTimeFormat));
    o.insert(QStringLiteral("timeZone"), timeZoneToGraph(zone));
    return o;
}

void applyRecurrence(const QJsonObject &recurrence, const Incidence::Ptr &incidence)
{
    const QJsonObject pattern = recurrence.value(QLatin1String("pattern")).toObject();
    const QJsonObject range = recurrence.value(QLatin1String("range")).toObject();
    if (pattern.isEmpty()) {
        return;
    }
    const QString type = pattern.value(QLatin1String("type")).toString();
    const int interval = pattern.value(QLatin1String("interval")).toInt(1);
    Recurrence *r = incidence->recurrence();

    if (type == QLatin1String("daily")) {
        r->setDaily(interval);
    } else if (type == QLatin1String("weekly")) {
        QBitArray days(7);
        static const QHash<QString, int> dayMap = {{QStringLiteral("monday"), 0},
                                                   {QStringLiteral("tuesday"), 1},
                                                   {QStringLiteral("wednesday"), 2},
                                                   {QStringLiteral("thursday"), 3},
                                                   {QStringLiteral("friday"), 4},
                                                   {QStringLiteral("saturday"), 5},
                                                   {QStringLiteral("sunday"), 6}};
        const QJsonArray daysOfWeek = pattern.value(QLatin1String("daysOfWeek")).toArray();
        for (const auto &d : daysOfWeek) {
            const int idx = dayMap.value(d.toString(), -1);
            if (idx >= 0) {
                days.setBit(idx);
            }
        }
        r->setWeekly(interval, days);
    } else if (type == QLatin1String("absoluteMonthly") || type == QLatin1String("relativeMonthly")) {
        r->setMonthly(interval);
    } else if (type == QLatin1String("absoluteYearly") || type == QLatin1String("relativeYearly")) {
        r->setYearly(interval);
    } else {
        qCWarning(GRAPH_LOG) << "unsupported recurrence pattern type" << type;
        return; // treat as single occurrence
    }

    const QString rangeType = range.value(QLatin1String("type")).toString();
    if (rangeType == QLatin1String("numbered")) {
        r->setDuration(range.value(QLatin1String("numberOfOccurrences")).toInt());
    } else if (rangeType == QLatin1String("endDate")) {
        const QDate end = QDate::fromString(range.value(QLatin1String("endDate")).toString(), Qt::ISODate);
        if (end.isValid()) {
            r->setEndDate(end);
        }
    }
}

QJsonObject recurrenceToJson(const Incidence::Ptr &incidence)
{
    if (!incidence->recurs()) {
        return {};
    }
    const Recurrence *r = incidence->recurrence();
    // Dates of the range are in the recurrence's zone, the one the start is written in.
    const bool allDay = r->allDay();
    const QDateTime anchor = incidence->dateTime(Incidence::RoleRecurrenceStart);
    const QTimeZone zone = allDay ? QTimeZone::utc() : writableZone(anchor);
    const QDate startDate = allDay ? anchor.date() : anchor.toTimeZone(zone).date();

    QJsonObject pattern;
    pattern.insert(QStringLiteral("interval"), qMax(1, static_cast<int>(r->frequency())));
    switch (r->recurrenceType()) {
    case Recurrence::rDaily:
        pattern.insert(QStringLiteral("type"), QStringLiteral("daily"));
        break;
    case Recurrence::rWeekly: {
        static const char *dayNames[] = {"monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday"};
        QJsonArray daysOfWeek;
        const QBitArray days = r->days();
        for (int i = 0; i < 7 && i < days.size(); ++i) {
            if (days.testBit(i)) {
                daysOfWeek.append(QLatin1String(dayNames[i]));
            }
        }
        if (daysOfWeek.isEmpty()) {
            // Graph requires at least one day; fall back to the start day.
            daysOfWeek.append(QLatin1String(dayNames[startDate.dayOfWeek() - 1]));
        }
        pattern.insert(QStringLiteral("type"), QStringLiteral("weekly"));
        pattern.insert(QStringLiteral("daysOfWeek"), daysOfWeek);
        break;
    }
    case Recurrence::rMonthlyDay:
        pattern.insert(QStringLiteral("type"), QStringLiteral("absoluteMonthly"));
        pattern.insert(QStringLiteral("dayOfMonth"), r->monthDays().isEmpty() ? startDate.day() : r->monthDays().constFirst());
        break;
    case Recurrence::rYearlyMonth:
        pattern.insert(QStringLiteral("type"), QStringLiteral("absoluteYearly"));
        pattern.insert(QStringLiteral("dayOfMonth"), startDate.day());
        pattern.insert(QStringLiteral("month"), startDate.month());
        break;
    default:
        // No Graph equivalent (e.g. "every first Monday"); write no recurrence
        // rather than a wrong one.
        return {};
    }

    // Graph requires range.type and range.startDate.
    QJsonObject rangeObj;
    rangeObj.insert(QStringLiteral("startDate"), startDate.toString(Qt::ISODate));
    rangeObj.insert(QStringLiteral("recurrenceTimeZone"), timeZoneToGraph(zone));
    const int duration = r->duration();
    if (duration > 0) {
        rangeObj.insert(QStringLiteral("type"), QStringLiteral("numbered"));
        rangeObj.insert(QStringLiteral("numberOfOccurrences"), duration);
    } else if (duration == 0 && r->endDateTime().isValid()) {
        const QDate endDate = allDay ? r->endDate() : r->endDateTime().toTimeZone(zone).date();
        rangeObj.insert(QStringLiteral("type"), QStringLiteral("endDate"));
        rangeObj.insert(QStringLiteral("endDate"), endDate.toString(Qt::ISODate));
    } else {
        rangeObj.insert(QStringLiteral("type"), QStringLiteral("noEnd"));
    }

    QJsonObject recurrence;
    recurrence.insert(QStringLiteral("pattern"), pattern);
    recurrence.insert(QStringLiteral("range"), rangeObj);
    return recurrence;
}

QString mimeType()
{
    return QStringLiteral("application/x-vnd.akonadi.calendar.event");
}

KCalendarCore::Event::Ptr toEvent(const QJsonObject &json)
{
    if (json.value(QLatin1String("id")).toString().isEmpty()) {
        return {};
    }
    auto event = Event::Ptr(new Event);
    const QString uid = json.value(QLatin1String("iCalUId")).toString();
    event->setUid(uid.isEmpty() ? json.value(QLatin1String("id")).toString() : uid);
    event->setSummary(json.value(QLatin1String("subject")).toString());

    const QJsonObject body = json.value(QLatin1String("body")).toObject();
    if (body.value(QLatin1String("contentType")).toString() == QLatin1String("text")) {
        event->setDescription(body.value(QLatin1String("content")).toString());
    } else {
        event->setDescription(json.value(QLatin1String("bodyPreview")).toString());
    }

    const bool allDay = json.value(QLatin1String("isAllDay")).toBool();
    event->setAllDay(allDay);
    QDateTime start = parseDateTimeTimeZone(json.value(QLatin1String("start")).toObject());
    QDateTime end = parseDateTimeTimeZone(json.value(QLatin1String("end")).toObject());
    if (allDay) {
        // Graph sends all-day boundaries as midnight in their own zone; take the dates
        // verbatim (converting them would shift the day on one side of UTC).
        if (start.isValid()) {
            start = QDateTime(start.date(), QTime(0, 0));
        }
        if (end.isValid()) {
            // Graph's all-day end is exclusive (midnight of the next day); KCalendarCore
            // expects the inclusive last day — otherwise every all-day event shows two days.
            end = QDateTime(end.date().addDays(-1), QTime(0, 0));
        }
    } else if (start.isValid()) {
        const QTimeZone startZone = eventZone(json, start);
        start = start.toTimeZone(startZone);
        // A series keeps one zone for both ends; a single event may end elsewhere
        // (a flight), so its end follows originalEndTimeZone when Graph names one.
        QTimeZone endZone = startZone;
        if (json.value(QLatin1String("recurrence")).toObject().isEmpty()) {
            const QTimeZone original = timeZoneFromGraph(json.value(QLatin1String("originalEndTimeZone")).toString());
            if (original.isValid()) {
                endZone = original;
            }
        }
        end = end.toTimeZone(endZone);
    }
    event->setDtStart(start);
    event->setDtEnd(end);

    event->setLocation(json.value(QLatin1String("location")).toObject().value(QLatin1String("displayName")).toString());

    const QJsonObject organizer = json.value(QLatin1String("organizer")).toObject().value(QLatin1String("emailAddress")).toObject();
    if (!organizer.isEmpty()) {
        event->setOrganizer(Person(organizer.value(QLatin1String("name")).toString(), organizer.value(QLatin1String("address")).toString()));
    }

    const QJsonArray attendees = json.value(QLatin1String("attendees")).toArray();
    for (const auto &a : attendees) {
        const QJsonObject ao = a.toObject();
        const QJsonObject email = ao.value(QLatin1String("emailAddress")).toObject();
        if (email.isEmpty()) {
            continue;
        }
        Attendee att(email.value(QLatin1String("name")).toString(), email.value(QLatin1String("address")).toString());
        const QString resp = ao.value(QLatin1String("status")).toObject().value(QLatin1String("response")).toString();
        if (resp == QLatin1String("accepted")) {
            att.setStatus(Attendee::Accepted);
        } else if (resp == QLatin1String("declined")) {
            att.setStatus(Attendee::Declined);
        } else if (resp == QLatin1String("tentativelyAccepted")) {
            att.setStatus(Attendee::Tentative);
        }
        event->addAttendee(att);
    }

    QStringList categories;
    const QJsonArray cats = json.value(QLatin1String("categories")).toArray();
    categories.reserve(cats.count());
    for (const auto &c : cats) {
        categories << c.toString();
    }
    event->setCategories(categories);

    if (json.value(QLatin1String("showAs")).toString() == QLatin1String("free")) {
        event->setTransparency(Event::Transparent);
    }
    const QString sensitivity = json.value(QLatin1String("sensitivity")).toString();
    if (sensitivity == QLatin1String("private")) {
        event->setSecrecy(Incidence::SecrecyPrivate);
    } else if (sensitivity == QLatin1String("confidential")) {
        event->setSecrecy(Incidence::SecrecyConfidential);
    }

    const QJsonObject recurrence = json.value(QLatin1String("recurrence")).toObject();
    if (!recurrence.isEmpty()) {
        applyRecurrence(recurrence, event);
    }

    return event;
}

QJsonObject toJson(const KCalendarCore::Event::Ptr &event)
{
    QJsonObject json;
    json.insert(QStringLiteral("subject"), event->summary());

    QJsonObject body;
    body.insert(QStringLiteral("contentType"), QStringLiteral("text"));
    body.insert(QStringLiteral("content"), event->description());
    json.insert(QStringLiteral("body"), body);

    const bool allDay = event->allDay();
    json.insert(QStringLiteral("isAllDay"), allDay);
    if (allDay) {
        json.insert(QStringLiteral("start"), toAllDayDateTime(event->dtStart().date()));
        // Mirror the inclusive/exclusive conversion from toEvent().
        json.insert(QStringLiteral("end"), toAllDayDateTime(event->dtEnd().date().addDays(1)));
    } else {
        json.insert(QStringLiteral("start"), toDateTimeTimeZone(event->dtStart()));
        json.insert(QStringLiteral("end"), toDateTimeTimeZone(event->dtEnd()));
    }

    if (!event->location().isEmpty()) {
        QJsonObject loc;
        loc.insert(QStringLiteral("displayName"), event->location());
        json.insert(QStringLiteral("location"), loc);
    }

    if (!event->categories().isEmpty()) {
        json.insert(QStringLiteral("categories"), QJsonArray::fromStringList(event->categories()));
    }
    json.insert(QStringLiteral("showAs"), event->transparency() == Event::Transparent ? QStringLiteral("free") : QStringLiteral("busy"));

    const QJsonObject recurrence = recurrenceToJson(event);
    if (!recurrence.isEmpty()) {
        json.insert(QStringLiteral("recurrence"), recurrence);
    }
    return json;
}
}
