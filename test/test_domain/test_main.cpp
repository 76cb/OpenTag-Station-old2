#include <unity.h>

#include "domain/printer.hpp"
#include "domain/weight.hpp"
#include "events/application_event.hpp"
#include "hardware/nfc/st25r3916b/wiring_guard.hpp"
#include "integrations/backend_capabilities.hpp"
#include "services/weight_reconciler.hpp"

using opentag::domain::EmptyWeightSource;
using opentag::domain::Toolhead;
using opentag::domain::WeightSnapshot;
using opentag::events::ApplicationEvent;
using opentag::events::EventQueue;
using opentag::events::EventType;
using opentag::integrations::BackendCapabilities;
using opentag::integrations::BackendCapability;
using opentag::services::ReconciliationDecision;
using opentag::services::WeightReconciler;

void setUp() {}
void tearDown() {}

void test_toolhead_numbering_is_translated_once() {
  const auto toolhead = Toolhead::from_zero_based_backend("xl", 4);
  TEST_ASSERT_EQUAL_INT(4, toolhead.backend_id);
  TEST_ASSERT_EQUAL_INT(5, toolhead.display_number);
  TEST_ASSERT_EQUAL_STRING("T5", toolhead.display_name.c_str());
}

void test_unstable_weight_cannot_reconcile() {
  WeightSnapshot snapshot;
  snapshot.physical = {741.8F, false};
  snapshot.empty_spool_grams = 192.7F;
  snapshot.empty_weight_source = EmptyWeightSource::openprinttag;

  const auto result = WeightReconciler::compare(snapshot, 5.0F);
  TEST_ASSERT_EQUAL_INT(
      static_cast<int>(ReconciliationDecision::unavailable),
      static_cast<int>(result.decision));
}

void test_large_weight_difference_requires_confirmation() {
  WeightSnapshot snapshot;
  snapshot.physical = {741.8F, true};
  snapshot.empty_spool_grams = 192.7F;
  snapshot.empty_weight_source = EmptyWeightSource::openprinttag;
  snapshot.spoolman_remaining_grams = 510.8F;
  snapshot.tag_remaining_grams = 511.0F;

  const auto result = WeightReconciler::compare(snapshot, 5.0F);
  TEST_ASSERT_FLOAT_WITHIN(0.01F, 549.1F, *result.measured_remaining_grams);
  TEST_ASSERT_EQUAL_INT(
      static_cast<int>(ReconciliationDecision::confirmation_required),
      static_cast<int>(result.decision));
}

void test_capabilities_are_explicit() {
  BackendCapabilities capabilities;
  capabilities.add(BackendCapability::get_toolheads);
  TEST_ASSERT_TRUE(capabilities.has(BackendCapability::get_toolheads));
  TEST_ASSERT_FALSE(capabilities.has(BackendCapability::map_toolhead));
}

void test_event_queue_is_bounded_and_fifo() {
  EventQueue<2> queue;
  TEST_ASSERT_TRUE(queue.push({EventType::tag_detected, 1}));
  TEST_ASSERT_TRUE(queue.push({EventType::weight_stable, 2}));
  TEST_ASSERT_FALSE(queue.push({EventType::spool_resolved, 3}));

  ApplicationEvent event{EventType::ota_failed, 0};
  TEST_ASSERT_TRUE(queue.pop(event));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(EventType::tag_detected), static_cast<int>(event.type));
  TEST_ASSERT_EQUAL_INT(1, event.value);
}

void test_unresolved_nfc_wiring_stays_disabled() {
  TEST_ASSERT_FALSE(opentag::hardware::nfc::st25r3916b_wiring_complete);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_toolhead_numbering_is_translated_once);
  RUN_TEST(test_unstable_weight_cannot_reconcile);
  RUN_TEST(test_large_weight_difference_requires_confirmation);
  RUN_TEST(test_capabilities_are_explicit);
  RUN_TEST(test_event_queue_is_bounded_and_fifo);
  RUN_TEST(test_unresolved_nfc_wiring_stays_disabled);
  return UNITY_END();
}
