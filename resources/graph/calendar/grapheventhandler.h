/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later

    Maps between Graph `event` resources and KCalendarCore::Event. Read (toEvent) covers
    the common fields plus recurrences; write (toJson) mirrors them back.
    Graph hands out start/end as UTC instants. Timed events are moved into the zone
    they were created in (recurrenceTimeZone / originalStartTimeZone), because a
    recurrence is expanded in the zone of its start: anchored to UTC, a series would
    drift by an hour at every daylight-saving change.
*/

#pragma once

#include <KCalendarCore/Event>
#include <QJsonObject>
#include <QString>
#include <QTimeZone>

namespace GraphEventHandler
{
/// Akonadi item content mime type for calendar events.
[[nodiscard]] QString mimeType();

/// Application name of the custom properties (X-KDE-GRAPH-...), shared with the task handler.
constexpr QByteArrayView CustomPropertyApp("GRAPH");

/// Graph event JSON -> KCalendarCore::Event (returns null on missing id).
[[nodiscard]] KCalendarCore::Event::Ptr toEvent(const QJsonObject &json);

/// Pass the source revision when moving an event to another calendar.
[[nodiscard]] QJsonObject toJson(const KCalendarCore::Event::Ptr &event, QStringView previousRevision = {});

/// Fingerprint the body and location read from Graph or sent on creation.
[[nodiscard]] QString eventRevision(const QJsonObject &json);

/// Invalidate only the fields sent in a PATCH whose reply was lost.
[[nodiscard]] QString unconfirmedRevision(QStringView previousRevision, const QJsonObject &patch);

/// Compute the revision for an update or a move before omitting unchanged fields.
[[nodiscard]] QString revisionAfterWrite(const QJsonObject &json, const QString &previousRevision);

/// Old items and previews have no full description to compare against.
[[nodiscard]] bool hasFullBody(const QString &revision);

struct EventUpdate {
    QJsonObject patch;
    QString revision;
};

/// Only commit the returned revision if Graph accepts the PATCH.
[[nodiscard]] EventUpdate toJsonForUpdate(const KCalendarCore::Event::Ptr &event, const QString &previousRevision);

/// Complete a move from a cached preview. Never create a copy without the full body.
[[nodiscard]] bool restoreBodyForMove(QJsonObject &copy, const QJsonObject &serverEvent, QStringView previousRevision = {});

/// Apply a Graph patternedRecurrence to an incidence (shared with the todo handler).
/// The incidence's dtStart must already be set.
void applyRecurrence(const QJsonObject &recurrence, const KCalendarCore::Incidence::Ptr &incidence);

/// Incidence recurrence -> Graph patternedRecurrence (empty if not recurring or the
/// rule has no Graph equivalent). Shared with the todo handler.
[[nodiscard]] QJsonObject recurrenceToJson(const KCalendarCore::Incidence::Ptr &incidence);

/// Graph time-zone name (Windows name such as "W. Europe Standard Time", IANA id or
/// "UTC") -> QTimeZone; invalid if the name is empty or unknown.
[[nodiscard]] QTimeZone timeZoneFromGraph(const QString &name);

/// Graph dateTimeTimeZone -> QDateTime in the zone it names. A missing zone means
/// UTC; an unknown one is logged and treated as UTC.
[[nodiscard]] QDateTime parseDateTimeTimeZone(const QJsonObject &dtz);

/// QDateTime -> Graph dateTimeTimeZone: the wall-clock time in its own zone, named
/// the Windows way; UTC for zones Graph has no name for. Floating times are taken
/// in the system zone.
[[nodiscard]] QJsonObject toDateTimeTimeZone(const QDateTime &dt);
}
