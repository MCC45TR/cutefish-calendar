// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <span>

#include <libical/ical.h>

// What differs between libical 3 and 4.
namespace ical {

inline icalcomponent* clone(icalcomponent* component)
{
#if ICAL_CHECK_VERSION(4, 0, 0)
    return icalcomponent_clone(component);
#else
    return icalcomponent_new_clone(component);
#endif
}

inline int seconds(icaldurationtype duration)
{
#if ICAL_CHECK_VERSION(4, 0, 0)
    // icaldurationtype_as_seconds() fails on a duration of days or weeks.
    return icaldurationtype_as_utc_seconds(duration);
#else
    return icaldurationtype_as_int(duration);
#endif
}

inline icaldurationtype durationFromSeconds(int seconds)
{
#if ICAL_CHECK_VERSION(4, 0, 0)
    // icaldurationtype_from_seconds() keeps them all as seconds, but a day in a
    // file is a calendar day, whatever its length.
    icaldurationtype duration = icaldurationtype_null_duration();
    duration.is_neg = seconds < 0;
    unsigned left = unsigned(std::abs(seconds));
    if (left % (7 * 86400) == 0) {
        duration.weeks = left / (7 * 86400);
        return duration;
    }
    duration.days = left / 86400;
    left %= 86400;
    duration.hours = left / 3600;
    left %= 3600;
    duration.minutes = left / 60;
    duration.seconds = left % 60;
    return duration;
#else
    return icaldurationtype_from_int(seconds);
#endif
}

// A recurrence rule of its own: changing it leaves the property it came from
// alone until store().
class Rule
{
public:
#if ICAL_CHECK_VERSION(4, 0, 0)
    Rule()
        : m_rule(icalrecurrencetype_new())
    {
    }

    explicit Rule(icalproperty* property)
        : m_rule(icalrecurrencetype_clone(icalproperty_get_rrule(property)))
    {
    }

    icalrecurrencetype* operator->() { return m_rule.get(); }
    const icalrecurrencetype* operator->() const { return m_rule.get(); }

    std::span<const short> days() const { return part(ICAL_BY_DAY); }
    std::span<const short> monthDays() const { return part(ICAL_BY_MONTH_DAY); }
    std::span<const short> months() const { return part(ICAL_BY_MONTH); }

    // Whether it has a part besides days, month days and months.
    bool hasOtherParts() const
    {
        return !part(ICAL_BY_SECOND).empty() || !part(ICAL_BY_MINUTE).empty() || !part(ICAL_BY_HOUR).empty()
                || !part(ICAL_BY_YEAR_DAY).empty() || !part(ICAL_BY_WEEK_NO).empty()
                || !part(ICAL_BY_SET_POS).empty();
    }

    void setDays(std::span<const short> days)
    {
        icalrecurrence_by_data& data = m_rule->by[ICAL_BY_DAY];
        if (icalrecur_resize_by(&data, short(days.size())))
            std::copy(days.begin(), days.end(), data.data);
    }

    icalrecur_iterator* iterator(icaltimetype start) const { return icalrecur_iterator_new(m_rule.get(), start); }
    void store(icalproperty* property) const { icalproperty_set_rrule(property, m_rule.get()); }
    icalproperty* newProperty() const { return icalproperty_new_rrule(m_rule.get()); }

private:
    std::span<const short> part(icalrecurrencetype_byrule by) const
    {
        const icalrecurrence_by_data& data = m_rule->by[by];
        return {data.data, size_t(data.size)};
    }

    struct Unref
    {
        void operator()(icalrecurrencetype* rule) const { icalrecurrencetype_unref(rule); }
    };

    std::unique_ptr<icalrecurrencetype, Unref> m_rule;
#else
    Rule() { icalrecurrencetype_clear(&m_rule); }

    explicit Rule(icalproperty* property)
        : m_rule(icalproperty_get_rrule(property))
    {
    }

    icalrecurrencetype* operator->() { return &m_rule; }
    const icalrecurrencetype* operator->() const { return &m_rule; }

    std::span<const short> days() const { return part(m_rule.by_day); }
    std::span<const short> monthDays() const { return part(m_rule.by_month_day); }
    std::span<const short> months() const { return part(m_rule.by_month); }

    // Whether it has a part besides days, month days and months.
    bool hasOtherParts() const
    {
        return !part(m_rule.by_second).empty() || !part(m_rule.by_minute).empty() || !part(m_rule.by_hour).empty()
                || !part(m_rule.by_year_day).empty() || !part(m_rule.by_week_no).empty()
                || !part(m_rule.by_set_pos).empty();
    }

    void setDays(std::span<const short> days)
    {
        const size_t count = std::min(days.size(), std::size(m_rule.by_day) - 1);
        std::copy_n(days.begin(), count, m_rule.by_day);
        m_rule.by_day[count] = ICAL_RECURRENCE_ARRAY_MAX;
    }

    icalrecur_iterator* iterator(icaltimetype start) const { return icalrecur_iterator_new(m_rule, start); }
    void store(icalproperty* property) const { icalproperty_set_rrule(property, m_rule); }
    icalproperty* newProperty() const { return icalproperty_new_rrule(m_rule); }

private:
    static std::span<const short> part(std::span<const short> values)
    {
        return values.first(size_t(std::ranges::find(values, short(ICAL_RECURRENCE_ARRAY_MAX)) - values.begin()));
    }

    icalrecurrencetype m_rule;
#endif
};

} // namespace ical
