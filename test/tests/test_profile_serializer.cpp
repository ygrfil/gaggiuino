#include "profiling_phases.h"
#include "mcu_comms.h"
#include "utils/test-utils.h"

void test_profile_serializer_works_correctly(void) {
  Profile profile;
  profile.phases.push_back({ PHASE_TYPE::PHASE_TYPE_PRESSURE, Transition(0.f, 10.f, TransitionCurve::EASE_IN_OUT, 1000), -1,  PhaseStopConditions{.time = 1000} });
  profile.phases.push_back({ PHASE_TYPE::PHASE_TYPE_FLOW, Transition(10.f, 5.f, TransitionCurve::LINEAR), 2.f,  PhaseStopConditions{.weight = 10.f} });
  profile.phases.push_back({ PHASE_TYPE::PHASE_TYPE_FLOW, Transition(10.f, 5.f, TransitionCurve::LINEAR), 3.f,  PhaseStopConditions{.pressureAbove = 2.f} });
  ProfileSerializer serializer;

  std::vector<uint8_t> serializedProfile = serializer.serializeProfile(profile);
  TEST_ASSERT_EQUAL(serializer.neededBufferSize(profile), serializedProfile.size());

  Profile deserializedProfile;
  serializer.deserializeProfile(serializedProfile, deserializedProfile);

  TEST_ASSERT_EQUAL(profile.phaseCount(), deserializedProfile.phaseCount());
  TEST_ASSERT_EQUAL_PROFILE(profile, deserializedProfile);
}

void test_profile_serializer_checks_payload_before_resizing(void) {
  ProfileSerializer serializer;
  Profile source;
  source.globalStopConditions.time = 90000;
  auto packet = serializer.serializeProfile(source);
  Profile destination;
  destination.addPhase(Phase{});
  serializer.deserializeProfile(packet, destination);
  TEST_ASSERT_EQUAL(0, destination.phaseCount());
  TEST_ASSERT_EQUAL(90000, destination.globalStopConditions.time);

  destination.globalStopConditions.time = 100;
  packet[0] = 1; // Header claims a phase but the payload contains none.
  serializer.deserializeProfile(packet, destination);
  TEST_ASSERT_EQUAL(100, destination.globalStopConditions.time);
  packet.clear();
  serializer.deserializeProfile(packet, destination);
  TEST_ASSERT_EQUAL(100, destination.globalStopConditions.time);
}

void runAllProfileSerializerTests(void) {
  RUN_TEST(test_profile_serializer_works_correctly);
  RUN_TEST(test_profile_serializer_checks_payload_before_resizing);
}
