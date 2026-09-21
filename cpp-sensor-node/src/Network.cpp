#include "Network.h"

#include <curl/curl.h>

#include <iostream>
#include <sstream>

NetworkClient::NetworkClient(std::string gatewayUrl) : gatewayUrl_(std::move(gatewayUrl)) {}

std::string NetworkClient::toJson(const Reading& reading) {
    std::ostringstream oss;
    oss << "{"
        << "\"sensor_id\":\"" << reading.sensorId << "\","
        << "\"sensor_type\":\"" << reading.sensorType << "\","
        << "\"value\":" << reading.value << ","
        << "\"timestamp_ms\":" << reading.timestampMs
        << "}";
    return oss.str();
}

bool NetworkClient::sendReading(const Reading& reading) {
    CURL* curl = curl_easy_init();
    if (!curl) {
        std::cerr << "Failed to initialize curl handle" << std::endl;
        return false;
    }

    const std::string payload = toJson(reading);

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, gatewayUrl_.c_str());
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(payload.size()));
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 5000L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    const CURLcode res = curl_easy_perform(curl);
    bool success = false;

    if (res != CURLE_OK) {
        std::cerr << "curl_easy_perform() failed: " << curl_easy_strerror(res) << std::endl;
    } else {
        long httpCode = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
        success = httpCode >= 200 && httpCode < 300;
        if (!success) {
            std::cerr << "Gateway responded with HTTP " << httpCode << std::endl;
        }
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return success;
}
