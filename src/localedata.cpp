// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "localedata.h"

#include <base/locale.h>
#include <unicode/dtitvfmt.h>
#include <unicode/gregocal.h>
#include <unicode/timezone.h>

#include <algorithm>
#include <cctype>
#include <memory>
#include <regex>

using cutefish::base::CalendarDate;
using cutefish::base::ClockTime;
using cutefish::base::Locale;

static Locale::FormatType formatType(LocaleData::Width width)
{
    switch (width) {
    case LocaleData::Width::Short:
        return Locale::FormatType::Short;
    case LocaleData::Width::Narrow:
        return Locale::FormatType::Narrow;
    case LocaleData::Width::Long:
        break;
    }
    return Locale::FormatType::Long;
}

static CalendarDate calendarDate(Date date)
{
    return CalendarDate{date.year(), date.month(), date.day()};
}

std::string LocaleData::language()
{
    return Locale::system().language();
}

std::string LocaleData::region()
{
    // "en_SG"; a script or other part may come between ("zh_Hans_CN").
    const std::string name = Locale::system().name();
    const size_t separator = name.find_last_of('_');
    if (separator == std::string::npos)
        return {};
    const std::string code = name.substr(separator + 1);
    const bool letters = code.size() == 2 && std::all_of(code.begin(), code.end(), [](unsigned char c) {
        return std::isupper(c);
    });
    return letters ? code : std::string();
}

bool LocaleData::isCjk()
{
    const std::string code = language();
    return code == "zh" || code == "ja" || code == "ko";
}

int LocaleData::firstDayOfWeek()
{
    return Locale::system().firstDayOfWeek();
}

std::vector<int> LocaleData::weekendDays()
{
    const std::vector<int> weekdays = Locale::system().weekdays();
    std::vector<int> days;
    for (int day = 1; day <= 7; ++day) {
        if (std::find(weekdays.begin(), weekdays.end(), day) == weekdays.end())
            days.push_back(day % 7);
    }
    return days;
}

bool LocaleData::use24Hour()
{
    const std::string format = Locale::system().timeFormat(Locale::FormatType::Short);
    return format.find_first_of("aA") == std::string::npos;
}

std::string LocaleData::monthName(int month, Width width)
{
    return Locale::system().standaloneMonthName(month, formatType(width));
}

std::string LocaleData::dayName(int weekday, Width width)
{
    return Locale::system().standaloneDayName(weekday == 0 ? 7 : weekday, formatType(width));
}

std::string LocaleData::timeText(Time time)
{
    if (!time.isValid())
        return {};
    return Locale::system().toString(ClockTime{time.hour(), time.minute(), time.second()}, Locale::FormatType::Short);
}

std::string LocaleData::hourText(int hour)
{
    std::string format = Locale::system().timeFormat(Locale::FormatType::Short);
    if (!use24Hour())
        format = std::regex_replace(format, std::regex("[:.]mm"), "", std::regex_constants::format_first_only);
    return Locale::system().toString(ClockTime{hour, 0}, format);
}

std::string LocaleData::longDate(Date date)
{
    if (!date.isValid())
        return {};
    return Locale::system().toString(calendarDate(date), Locale::FormatType::Long);
}

std::vector<std::pair<std::string, bool>> LocaleData::periodTitle(Period period, Date date, Date until,
                                                                 const std::string& localeId)
{
    if (!date.isValid())
        return {};
    if (!until.isValid())
        until = date;
    const auto numericTitle = [&] {
        const auto label = [period](Date value) {
            const std::string iso = value.toIsoString();
            if (period == Period::Day)
                return iso;
            return iso.substr(0, period == Period::Year ? iso.find('-', 1) : iso.rfind('-'));
        };
        std::string title = label(date);
        const std::string end = label(until);
        if (title != end)
            title += " – " + end;
        return std::vector<std::pair<std::string, bool>>{{title, period != Period::Year}};
    };

    const char* skeleton = "yMMMM";
    if (period == Period::Day)
        skeleton = "yMMMMEEEEd";
    else if (period == Period::Year)
        skeleton = "y";
    else if (date != until)
        skeleton = "yMMM";

    const std::string id = localeId.empty() ? Locale::system().formatsId() : localeId;
    icu::Locale locale = icu::Locale::createFromName(id.c_str());
    if (locale.isBogus())
        return numericTitle();
    UErrorCode status = U_ZERO_ERROR;
    locale.setKeywordValue("calendar", "gregorian", status);
    std::unique_ptr<icu::DateIntervalFormat> formatter(
            icu::DateIntervalFormat::createInstance(icu::UnicodeString::fromUTF8(skeleton), locale, status));
    if (U_FAILURE(status) || !formatter)
        return numericTitle();

    // Date uses the Gregorian calendar even before the historical cutover.
    icu::GregorianCalendar first(*icu::TimeZone::getGMT(), locale, status);
    first.setGregorianChange(U_DATE_MIN, status);
    icu::GregorianCalendar last(first);
    constexpr double day = 86400000.0;
    first.setTime(date.daysSinceEpoch() * day, status);
    last.setTime(until.daysSinceEpoch() * day, status);
    const auto formatted = formatter->formatToValue(first, last, status);
    const icu::UnicodeString text = formatted.toString(status);
    if (U_FAILURE(status) || text.isEmpty())
        return numericTitle();

    std::vector<std::pair<std::string, bool>> parts;
    int32_t start = 0;
    bool bold = false;
    const auto append = [&](int32_t end) {
        std::string part;
        text.tempSubStringBetween(start, end).toUTF8String(part);
        parts.emplace_back(std::move(part), bold);
        start = end;
    };
    icu::ConstrainedFieldPosition field;
    field.constrainCategory(UFIELD_CATEGORY_DATE);
    while (formatted.nextPosition(field, status)) {
        const bool emphasize = field.getField() != UDAT_YEAR_FIELD;
        if (emphasize != bold && field.getStart() > start)
            append(field.getStart());
        bold = emphasize;
    }
    append(text.length());
    return parts;
}

std::string LocaleData::monthYear(Date date)
{
    std::string title;
    for (const auto& part : periodTitle(Period::Month, date))
        title += part.first;
    return title;
}
