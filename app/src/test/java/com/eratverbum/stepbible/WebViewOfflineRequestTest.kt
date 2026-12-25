package com.eratverbum.stepbible

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class WebViewOfflineRequestTest {

    @Test
    fun hasUsableInternet_requiresInternetAndValidation() {
        assertTrue(hasUsableInternet(hasInternet = true, isValidated = true))
        assertFalse(hasUsableInternet(hasInternet = true, isValidated = false))
        assertFalse(hasUsableInternet(hasInternet = false, isValidated = true))
        assertFalse(hasUsableInternet(hasInternet = false, isValidated = false))
    }

    @Test
    fun isLocalServerHost_matchesOnlyExactLoopbackHosts() {
        assertTrue(isLocalServerHost("127.0.0.1"))
        assertTrue(isLocalServerHost("localhost"))
        assertTrue(isLocalServerHost("LOCALHOST"))
        assertTrue(isLocalServerHost("::1"))
        assertTrue(isLocalServerHost("[::1]"))

        assertFalse(isLocalServerHost(null))
        assertFalse(isLocalServerHost(""))
        assertFalse(isLocalServerHost("10.0.0.1"))
        assertFalse(isLocalServerHost("192.168.1.10"))
        assertFalse(isLocalServerHost("localhost.evil.com"))
        assertFalse(isLocalServerHost("127.0.0.1.evil.com"))
        assertFalse(isLocalServerHost("stepbible.org"))
    }

    @Test
    fun shouldBlockExternalRequest_offlineBlocksExternalHttpAndHttps() {
        assertTrue(shouldBlockExternalRequest("http", "example.com", offline = true))
        assertTrue(shouldBlockExternalRequest("https", "maps.googleapis.com", offline = true))
        assertTrue(shouldBlockExternalRequest("HTTPS", "US.STEPBIBLE.ORG", offline = true))
    }

    @Test
    fun shouldBlockExternalRequest_onlineAllowsExternalSources() {
        assertFalse(shouldBlockExternalRequest("http", "example.com", offline = false))
        assertFalse(shouldBlockExternalRequest("https", "maps.googleapis.com", offline = false))
        assertFalse(shouldBlockExternalRequest("https", "us.stepbible.org", offline = false))
    }

    @Test
    fun shouldBlockExternalRequest_neverBlocksLocalServerRequests() {
        assertFalse(shouldBlockExternalRequest("http", "127.0.0.1", offline = true))
        assertFalse(shouldBlockExternalRequest("http", "localhost", offline = true))
        assertFalse(shouldBlockExternalRequest("http", "::1", offline = true))
        assertFalse(shouldBlockExternalRequest("http", "[::1]", offline = true))
    }

    @Test
    fun shouldBlockExternalRequest_neverBlocksNonHttpSchemes() {
        assertFalse(shouldBlockExternalRequest("data", null, offline = true))
        assertFalse(shouldBlockExternalRequest("blob", null, offline = true))
        assertFalse(shouldBlockExternalRequest("file", null, offline = true))
        assertFalse(shouldBlockExternalRequest("about", null, offline = true))
        assertFalse(shouldBlockExternalRequest(null, "example.com", offline = true))
    }
}
