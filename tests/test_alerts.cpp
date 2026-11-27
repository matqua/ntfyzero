// SPDX-License-Identifier: MIT
// One or more tests per row of the PLAN section 4 alert table.

#include "test_harness.h"

#include "alerts.h"
#include "util.h"

using namespace core;

namespace {

constexpr UnixTime kNow = 1'800'000'000;

AlertContext ctx(int minute = 12 * 60) {
    AlertContext c;
    c.now = kNow;
    c.local_minute_of_day = minute;
    return c;
}

AlertDecision run(const GlobalAlertSettings& g, const TopicAlertOverrides& o, int priority,
                  const AlertContext& c = ctx(), EventType event = EventType::Message) {
    return decide(resolve(g, o), event, priority, c);
}

}  // namespace

TEST(alert_defaults_notify_with_sound_and_popup) {
    const auto d = run({}, {}, 3);
    CHECK(d.notify);
    CHECK(d.sound);
    CHECK(d.popup);
    CHECK(!d.flash);
    CHECK(!d.repeat);
    CHECK_EQ(d.tone, "chime");
    CHECK_EQ(d.volume, 80);
}

// Row: Alerts enabled.
TEST(alert_row_enabled) {
    GlobalAlertSettings g;
    TopicAlertOverrides o;
    g.alerts_enabled = false;
    CHECK(!run(g, o, 5).notify);
    CHECK(run(g, o, 5).suppressed_by == AlertSuppression::Disabled);
    o.alerts_enabled = true;
    CHECK(run(g, o, 3).notify);
    g.alerts_enabled = true;
    o.alerts_enabled = false;
    CHECK(!run(g, o, 5).notify);
}

// Row: Minimum priority.
TEST(alert_row_min_priority) {
    GlobalAlertSettings g;
    TopicAlertOverrides o;
    g.min_priority = 4;
    CHECK(!run(g, o, 3).notify);
    CHECK(run(g, o, 3).suppressed_by == AlertSuppression::BelowMinPriority);
    CHECK(run(g, o, 4).notify);
    o.min_priority = 2;
    CHECK(run(g, o, 2).notify);
    CHECK(!run(g, o, 1).notify);
}

// Row: Mute (topic only), stored as an end time.
TEST(alert_row_mute) {
    GlobalAlertSettings g;
    TopicAlertOverrides o;
    o.muted_until = kNow + 30 * 60;
    CHECK(!run(g, o, 3).notify);
    CHECK(run(g, o, 3).suppressed_by == AlertSuppression::Muted);
    auto later = ctx();
    later.now = kNow + 31 * 60;
    CHECK(run(g, o, 3, later).notify);  // mute expired
    o.muted_until = kMutedForever;
    CHECK(!run(g, o, 4, later).notify);
    CHECK(o.is_muted(kNow));
}

// Row: Sound.
TEST(alert_row_sound) {
    GlobalAlertSettings g;
    g.tones_by_priority = false;
    TopicAlertOverrides o;
    g.sound_enabled = false;
    auto d = run(g, o, 3);
    CHECK(d.notify);
    CHECK(!d.sound);
    o.sound = SoundChoice{true, "bell"};
    d = run(g, o, 3);
    CHECK(d.sound);
    CHECK_EQ(d.tone, "bell");
    o.sound = SoundChoice{false, ""};
    g.sound_enabled = true;
    CHECK(!run(g, o, 3).sound);
}

// Row: Sound by priority. Urgent gets a distinct tone by default.
TEST(alert_row_sound_by_priority) {
    GlobalAlertSettings g;
    TopicAlertOverrides o;
    CHECK_EQ(run(g, o, 3).tone, "chime");
    CHECK_EQ(run(g, o, 4).tone, "chime");
    CHECK_EQ(run(g, o, 5).tone, "alarm");
    g.priority_tones.high = "ping";
    CHECK_EQ(run(g, o, 4).tone, "ping");
    o.priority_tones = PriorityTones{"", "", "siren"};
    CHECK_EQ(run(g, o, 5).tone, "siren");
    CHECK_EQ(run(g, o, 4).tone, "chime");  // override replaces the whole table
    g.tones_by_priority = false;
    o.priority_tones.reset();
    CHECK_EQ(run(g, o, 5).tone, "chime");
}

// Row: Volume.
TEST(alert_row_volume) {
    GlobalAlertSettings g;
    TopicAlertOverrides o;
    g.volume = 40;
    CHECK_EQ(run(g, o, 3).volume, 40);
    o.volume = 100;
    CHECK_EQ(run(g, o, 3).volume, 100);
    o.volume = 0;
    const auto d = run(g, o, 3);
    CHECK(d.notify);
    CHECK(!d.sound);
}

// Row: On-screen popup.
TEST(alert_row_popup) {
    GlobalAlertSettings g;
    TopicAlertOverrides o;
    g.popup = false;
    CHECK(!run(g, o, 3).popup);
    o.popup = true;
    CHECK(run(g, o, 3).popup);
}

// Row: Screen flash on high and urgent.
TEST(alert_row_flash) {
    GlobalAlertSettings g;
    TopicAlertOverrides o;
    CHECK(!run(g, o, 3).flash);
    CHECK(run(g, o, 4).flash);
    CHECK(run(g, o, 5).flash);
    o.flash = false;
    CHECK(!run(g, o, 5).flash);
}

// Row: Repeat until acknowledged, urgent only.
TEST(alert_row_repeat) {
    GlobalAlertSettings g;
    TopicAlertOverrides o;
    CHECK(!run(g, o, 5).repeat);
    g.repeat_urgent = true;
    CHECK(run(g, o, 5).repeat);
    CHECK_EQ(run(g, o, 5).repeat_interval_seconds, 30);
    CHECK(!run(g, o, 4).repeat);
    o.repeat_urgent = false;
    CHECK(!run(g, o, 5).repeat);
    o.repeat_urgent = true;
    o.sound = SoundChoice{false, ""};
    CHECK(!run(g, o, 5).repeat);  // nothing to repeat without sound
}

// Row: Quiet hours (global only).
TEST(alert_row_quiet_hours) {
    GlobalAlertSettings g;
    g.quiet_hours = {true, 22 * 60, 7 * 60};
    g.urgent_bypass = false;
    TopicAlertOverrides o;
    auto night = run(g, o, 4, ctx(23 * 60));
    CHECK(night.notify);
    CHECK(night.popup);
    CHECK(night.quiet_hours);
    CHECK(!night.sound);
    CHECK(!night.flash);
    CHECK(!run(g, o, 3, ctx(6 * 60 + 59)).sound);
    CHECK(run(g, o, 3, ctx(7 * 60)).sound);
    CHECK(run(g, o, 3, ctx(12 * 60)).sound);
    g.quiet_hours = {true, 9 * 60, 17 * 60};  // daytime window
    CHECK(!run(g, o, 3, ctx(12 * 60)).sound);
    CHECK(run(g, o, 3, ctx(18 * 60)).sound);
    CHECK(!in_quiet_hours({false, 0, 1439}, 100));
}

// Row: Urgent bypasses quiet hours and mute.
TEST(alert_row_urgent_bypass) {
    GlobalAlertSettings g;
    g.quiet_hours = {true, 22 * 60, 7 * 60};
    TopicAlertOverrides o;
    o.muted_until = kMutedForever;
    auto d = run(g, o, 5, ctx(23 * 60));
    CHECK(d.notify);
    CHECK(d.sound);
    CHECK(!d.quiet_hours);
    CHECK(!run(g, o, 4, ctx(23 * 60)).notify);  // only priority 5
    o.urgent_bypass = false;
    CHECK(!run(g, o, 5, ctx(23 * 60)).notify);
    o.muted_until = 0;
    d = run(g, o, 5, ctx(23 * 60));
    CHECK(d.notify);
    CHECK(!d.sound);
}

TEST(alert_never_for_open_topic_view_replay_or_control_events) {
    GlobalAlertSettings g;
    TopicAlertOverrides o;
    auto c = ctx();
    c.topic_view_open = true;
    CHECK(!run(g, o, 5, c).notify);
    CHECK(run(g, o, 5, c).suppressed_by == AlertSuppression::TopicViewOpen);
    c = ctx();
    c.replayed_history = true;
    CHECK(!run(g, o, 5, c).notify);
    CHECK(!run(g, o, 5, ctx(), EventType::MessageClear).notify);
    CHECK(!run(g, o, 5, ctx(), EventType::MessageDelete).notify);
    CHECK(!run(g, o, 5, ctx(), EventType::Keepalive).notify);
}

TEST(alert_inherit_follows_later_global_changes) {
    GlobalAlertSettings g;
    TopicAlertOverrides o;  // inherits everything
    CHECK(run(g, o, 3).sound);
    g.sound_enabled = false;
    g.min_priority = 3;
    g.volume = 10;
    g.popup = false;
    CHECK(!run(g, o, 3).sound);
    CHECK(!run(g, o, 2).notify);
    CHECK(!run(g, o, 3).popup);
    g.sound_enabled = true;
    CHECK_EQ(run(g, o, 3).volume, 10);
    CHECK(!o.has_overrides());
}

TEST(alert_tone_names_fall_back) {
    CHECK_EQ(known_tone("alarm"), std::string("alarm"));
    CHECK_EQ(known_tone("no-such-tone"), tone_names().front());
    CHECK_EQ(known_tone(""), tone_names().front());
}

TEST(alert_batch_prefers_highest_priority_then_latest) {
    const GlobalAlertSettings g;
    std::vector<int> priorities{3, 5, 3, 4, 5};
    std::vector<AlertDecision> decisions;
    for (const int p : priorities) {
        decisions.push_back(run(g, {}, p));
    }
    const auto batch = combine(decisions, priorities);
    CHECK_EQ(batch.notified, 5);
    CHECK_EQ(batch.popup_index, 4);
    CHECK_EQ(batch.sound_index, 4);
    CHECK_EQ(batch.repeat_index, -1);  // repeat is off by default
    CHECK_EQ(batch.flash_priority, 5);
}

TEST(alert_batch_skips_suppressed_and_respects_parts) {
    GlobalAlertSettings g;
    g.repeat_urgent = true;
    TopicAlertOverrides silent;
    silent.sound = SoundChoice{false, ""};
    TopicAlertOverrides off;
    off.alerts_enabled = false;
    std::vector<int> priorities{5, 5, 2};
    std::vector<AlertDecision> decisions{run(g, off, 5), run(g, silent, 5), run(g, {}, 2)};
    const auto batch = combine(decisions, priorities);
    CHECK_EQ(batch.notified, 2);
    CHECK_EQ(batch.popup_index, 1);
    CHECK_EQ(batch.sound_index, 2);   // the silent urgent message plays nothing
    CHECK_EQ(batch.repeat_index, -1); // repeat needs sound
    CHECK_EQ(batch.flash_priority, 5);
}

TEST(alert_batch_empty) {
    const auto batch = combine({}, {});
    CHECK_EQ(batch.notified, 0);
    CHECK_EQ(batch.popup_index, -1);
    CHECK_EQ(batch.flash_priority, 0);
}

TEST(clock_time_parsing) {
    CHECK_EQ(parse_clock_time("07:30"), 450);
    CHECK_EQ(parse_clock_time("7:30"), 450);
    CHECK_EQ(parse_clock_time("2215"), 1335);
    CHECK_EQ(parse_clock_time("22"), 1320);
    CHECK_EQ(parse_clock_time(" 0:00 "), 0);
    CHECK_EQ(parse_clock_time("23:59"), 1439);
    CHECK_EQ(parse_clock_time("24:00"), -1);
    CHECK_EQ(parse_clock_time("12:60"), -1);
    CHECK_EQ(parse_clock_time("12:5"), -1);
    CHECK_EQ(parse_clock_time("ab"), -1);
    CHECK_EQ(parse_clock_time(""), -1);
    CHECK_EQ(parse_clock_time("12345"), -1);
}
