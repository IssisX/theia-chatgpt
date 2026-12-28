package com.issisx.impactforge
import org.junit.Assert.*
import org.junit.Test
class SetupTest {
    @Test fun fasterApproachHasHigherDisplayedSpeed() {
        assertTrue(Setup(speed=1.4f).speedMph > Setup(speed=1.0f).speedMph)
    }
    @Test fun escapeSpeedOfDefaultSetupIsInMilesPerHour() {
        assertTrue(Setup().speedMph in 20000..25000)
    }
}
