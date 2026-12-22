# race-cli present with snapshots far apart (--every): every contact effect
# must still put the contact badge on a snapshot (the badge is shown once even
# when the next snapshot comes after the badge window).
execute_process(COMMAND ${CMD} --out "${OUTPUT}" RESULT_VARIABLE result ERROR_VARIABLE errors)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "race-cli present failed: ${result} ${errors}")
endif()
file(READ "${OUTPUT}" stream)
string(REGEX MATCHALL "\"effectId\":\"contact\"" effects "${stream}")
string(REGEX MATCHALL "\"badges\":\\[[^]]*\"contact\"" badges "${stream}")
list(LENGTH effects effectCount)
list(LENGTH badges badgeCount)
if(effectCount EQUAL 0)
    message(FATAL_ERROR "the race has no contact; pick another input for this test")
endif()
if(badgeCount LESS effectCount)
    message(FATAL_ERROR "${effectCount} contacts but only ${badgeCount} contact badges")
endif()
