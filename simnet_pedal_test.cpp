#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <hidclass.h>
#include <iostream>
#include <hidsdi.h>
#include <vector>
#include <format>
#include <thread>

#pragma comment(lib, "hid.lib")
#pragma comment(lib, "SetupAPI.lib")

using Buffer = std::vector<uint8_t>;

std::wstring GetHidDevicePath(DWORD vendorId, DWORD productId);
void testReadPedalInfo(HANDLE handle);
void testHapticUnits(HANDLE handle);
void testRGBLed(HANDLE handle);

int main()
{
	constexpr DWORD vendorId			 = 0xCAFE;
	constexpr DWORD productId			 = 0xA301;
	constexpr wchar_t manufacturerName[] = L"Simnet";
	constexpr wchar_t productName[]		 = L"SP Pro Pedal";

	// Get the path of the USB HID
	std::wstring devicePath = GetHidDevicePath(vendorId, productId);
	if (devicePath.empty()) {
		std::cerr << "Failed to obtain the device path." << std::endl;
		return -1;
	}
	// Get device handle
	HANDLE handle = ::CreateFile(devicePath.c_str(), GENERIC_READ | GENERIC_WRITE,
								 FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
								 nullptr);

	if (handle == INVALID_HANDLE_VALUE) {
		std::cerr << "Failed to open device." << std::endl;
		return -1;
	}

	////////////////////////////////////////////////////////////////////////////////
	// test start.
	testReadPedalInfo(handle);

	testHapticUnits(handle);

	testRGBLed(handle);

	// test end.
	////////////////////////////////////////////////////////////////////////////////

	// Close device handle
	::CloseHandle(handle);
	return 1;
}

// Function to get the device path of the USB HID device
std::wstring GetHidDevicePath(DWORD vendorId, DWORD productId)
{
	// Define the GUID for HID class devices
	GUID hidGuid;
	HidD_GetHidGuid(&hidGuid);

	// Get a handle to the device information set for HID devices
	HDEVINFO devInfo
		= SetupDiGetClassDevs(&hidGuid, nullptr, nullptr, DIGCF_DEVICEINTERFACE | DIGCF_PRESENT);
	if (devInfo == INVALID_HANDLE_VALUE) {
		std::cerr << "Failed to get device information set" << std::endl;
		return L"";
	}

	std::wstring devicePath = L"";

	// Prepare the device interface data structure
	SP_DEVICE_INTERFACE_DATA devInterfaceData = {};
	devInterfaceData.cbSize					  = sizeof(SP_DEVICE_INTERFACE_DATA);

	// Enumerate through all the devices in the device information set
	for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devInfo, nullptr, &hidGuid, i, &devInterfaceData);
		 ++i) {
		// Get the required buffer size
		DWORD requiredSize = 0;
		SetupDiGetDeviceInterfaceDetail(devInfo, &devInterfaceData, nullptr, 0, &requiredSize,
										nullptr);

		// Allocate memory for the device interface detail structure
		PSP_DEVICE_INTERFACE_DETAIL_DATA devInterfaceDetailData
			= (PSP_DEVICE_INTERFACE_DETAIL_DATA)malloc(requiredSize);
		devInterfaceDetailData->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA);

		// Get the device interface detail structure
		if (SetupDiGetDeviceInterfaceDetail(devInfo, &devInterfaceData, devInterfaceDetailData,
											requiredSize, nullptr, nullptr)) {
			// Open the device using the device path
			HANDLE deviceHandle = CreateFile(devInterfaceDetailData->DevicePath,
											 GENERIC_READ | GENERIC_WRITE,
											 FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
											 OPEN_EXISTING, 0, nullptr);
			if (deviceHandle != INVALID_HANDLE_VALUE) {
				// Get the attributes of the opened device
				HIDD_ATTRIBUTES hidAttributes = {};
				hidAttributes.Size			  = sizeof(HIDD_ATTRIBUTES);
				if (HidD_GetAttributes(deviceHandle, &hidAttributes)) {
					// Check if the vendor ID and product ID match
					if (hidAttributes.VendorID == vendorId
						&& hidAttributes.ProductID == productId) {
						devicePath = devInterfaceDetailData->DevicePath;
						break;
					}
				} else {
					// std::cerr << "Failed to get device attributes" << std::endl;
				}

				CloseHandle(deviceHandle);
			} else {
				// std::cerr << "Failed to open the device" << std::endl;
			}
		} else {
			std::cerr << "Failed to get device interface detail" << std::endl;
		}

		free(devInterfaceDetailData);
	}

	SetupDiDestroyDeviceInfoList(devInfo);

	return devicePath;
}

constexpr uint32_t cal_mask(uint8_t bit_n)
{
	return 1 << bit_n;
}

constexpr uint32_t MASK_LED_ENABLE		  = cal_mask(0);
constexpr uint32_t MASK_LED_COUNT		  = cal_mask(1);
constexpr uint32_t MASK_HAPTIC0_TYPE	  = cal_mask(2);
constexpr uint32_t MASK_HAPTIC0_INTENSITY = cal_mask(3);
constexpr uint32_t MASK_HAPTIC1_TYPE	  = cal_mask(4);
constexpr uint32_t MASK_HAPTIC1_INTENSITY = cal_mask(5);
constexpr uint32_t MASK_HAPTIC2_TYPE	  = cal_mask(6);
constexpr uint32_t MASK_HAPTIC2_INTENSITY = cal_mask(7);

enum HapticType {
	HAPTIC_TYPE_LINEAR_MOTOR,
	HAPTIC_TYPE_RUMBLE_MOTOR,
	HAPTIC_TYPE_TACTILE_TRANSDUCER,
};

enum HapticIntensity {
	HAPTIC_INTENSITY_STRONG,
	HAPTIC_INTENSITY_QUIET,
};

void setHapitcType(HANDLE handle, uint8_t channel, HapticType type)
{
	// Get the HIDP_CAPS
	HIDP_CAPS caps;
	PHIDP_PREPARSED_DATA preparsedData;
	if (HidD_GetPreparsedData(handle, &preparsedData) && HidP_GetCaps(preparsedData, &caps)) {
		HidD_FreePreparsedData(preparsedData);
	} else {
		std::cout << "HidD_GetPreparsedData || HidP_GetCaps failed." << std::endl;
		return;
	}

	Buffer buffer(caps.OutputReportByteLength, 0);

	if (channel >= 3) {
		return;
	}
	uint32_t mask_array[3] = {MASK_HAPTIC0_TYPE, MASK_HAPTIC1_TYPE, MASK_HAPTIC2_TYPE};
	uint32_t mask = mask_array[channel];

	buffer[0]  = 0xF6;
	buffer[1] = mask & 0xFF;
	buffer[2] = (mask >> 8) & 0xFF;
	buffer[3] = (mask >> 16) & 0xFF;
	buffer[4] = (mask >> 24) & 0xFF;
	buffer[5]  = 0; // Enable RGB LED power supply. 0: off, 1: on
	buffer[6]  = 0; // RGB LED counts
	buffer[7]  = 0; // haptic0_type
	buffer[8]  = 0; // haptic0_intensity
	buffer[9]  = 0; // haptic1_type
	buffer[10] = 0; // haptic1_intensity
	buffer[11] = 0; // haptic2_type
	buffer[12] = 0; // haptic2_intensity

	buffer[7 + channel * 2] = type;

	if (!HidD_SetFeature(handle, buffer.data(), (ULONG)buffer.size())) {
		std::cout << "  set haptic intensity failed." << std::endl;
	}
}

void setHapitcIntensity(HANDLE handle, uint8_t channel, HapticIntensity intensity)
{
	// Get the HIDP_CAPS
	HIDP_CAPS caps;
	PHIDP_PREPARSED_DATA preparsedData;
	if (HidD_GetPreparsedData(handle, &preparsedData) && HidP_GetCaps(preparsedData, &caps)) {
		HidD_FreePreparsedData(preparsedData);
	} else {
		std::cout << "HidD_GetPreparsedData || HidP_GetCaps failed." << std::endl;
		return;
	}

	Buffer buffer(caps.OutputReportByteLength, 0);

	if (channel >= 3) {
		return;
	}
	uint32_t mask_array[3] = {MASK_HAPTIC0_INTENSITY, MASK_HAPTIC1_INTENSITY, MASK_HAPTIC2_INTENSITY};
	uint32_t mask = mask_array[channel];

	buffer[0]  = 0xF6;
	buffer[1] = mask & 0xFF;
	buffer[2] = (mask >> 8) & 0xFF;
	buffer[3] = (mask >> 16) & 0xFF;
	buffer[4] = (mask >> 24) & 0xFF;
	buffer[5]  = 0; // Enable RGB LED power supply. 0: off, 1: on
	buffer[6]  = 0; // RGB LED counts
	buffer[7]  = 0; // haptic0_type
	buffer[8]  = 0; // haptic0_intensity
	buffer[9]  = 0; // haptic1_type
	buffer[10] = 0; // haptic1_intensity
	buffer[11] = 0; // haptic2_type
	buffer[12] = 0; // haptic2_intensity

	buffer[8 + channel * 2] = intensity;

	if (!HidD_SetFeature(handle, buffer.data(), (ULONG)buffer.size())) {
		std::cout << "  set haptic intensity failed." << std::endl;
	}
}

uint8_t getLedCount(HANDLE handle)
{
	Buffer buffer(64, 0);

	buffer[0] = 0xF6;
	if (HidD_GetFeature(handle, buffer.data(), (ULONG)buffer.size())) {
		/*
		buffer[0]  // 0xF6
		buffer[1] ~ buffer[4] // mask
		buffer[5]  // Enable RGB LED power supply. 0: off, 1: on
		buffer[6]  // RGB LED counts
		buffer[7]  // haptic0_type
		buffer[8]  // haptic0_intensity
		buffer[9]  // haptic1_type
		buffer[10] // haptic1_intensity
		buffer[11] // haptic2_type
		buffer[12] // haptic2_intensity
		*/
		return buffer[6];
	} else {
		std::cout << "GetFeature 0xF6 failed" << std::endl;
		return 0;
	}
}

HapticIntensity getHapticIntensity(HANDLE handle, uint8_t channel)
{
	if (channel >= 3) {
		return HapticIntensity::HAPTIC_INTENSITY_QUIET;
	}

	Buffer buffer(64, 0);

	buffer[0] = 0xF6;
	if (HidD_GetFeature(handle, buffer.data(), (ULONG)buffer.size())) {
		/*
		buffer[0]  // 0xF6
		buffer[1] ~ buffer[4] // mask
		buffer[5]  // Enable RGB LED power supply. 0: off, 1: on
		buffer[6]  // RGB LED counts
		buffer[7]  // haptic0_type
		buffer[8]  // haptic0_intensity
		buffer[9]  // haptic1_type
		buffer[10] // haptic1_intensity
		buffer[11] // haptic2_type
		buffer[12] // haptic2_intensity
		*/
		return static_cast<HapticIntensity>(buffer[8 + channel * 2]);
	} else {
		std::cout << "GetFeature 0xF6 failed" << std::endl;
		return HapticIntensity::HAPTIC_INTENSITY_QUIET;
	}
}

HapticType getHapticType(HANDLE handle, uint8_t channel)
{
	if (channel >= 3) {
		return HapticType::HAPTIC_TYPE_LINEAR_MOTOR;
	}

	Buffer buffer(64, 0);

	buffer[0] = 0xF6;
	if (HidD_GetFeature(handle, buffer.data(), (ULONG)buffer.size())) {
		/*
		buffer[0]  // 0xF6
		buffer[1] ~ buffer[4] // mask
		buffer[5]  // Enable RGB LED power supply. 0: off, 1: on
		buffer[6]  // RGB LED counts
		buffer[7]  // haptic0_type
		buffer[8]  // haptic0_intensity
		buffer[9]  // haptic1_type
		buffer[10] // haptic1_intensity
		buffer[11] // haptic2_type
		buffer[12] // haptic2_intensity
		*/
		return static_cast<HapticType>(buffer[7 + channel * 2]);
	} else {
		std::cout << "GetFeature 0xF6 failed" << std::endl;
		return HapticType::HAPTIC_TYPE_LINEAR_MOTOR;
	}
}

void testReadPedalInfo(HANDLE handle)
{
	std::cout << "readPedalInfoTest:" << std::endl;

	// Get HID device attributes
	HIDD_ATTRIBUTES hidAttributes;
	hidAttributes.Size = sizeof(HIDD_ATTRIBUTES);

	if (HidD_GetAttributes(handle, &hidAttributes)) {
		// Print device attributes
		std::cout << std::format("  Vendor ID: 0x{:X}\n", hidAttributes.VendorID);
		std::cout << std::format("  Product ID: 0x{:X}\n", hidAttributes.ProductID);
	}

	// Get Manufacturer String
	WCHAR manufacturerString[256];
	if (HidD_GetManufacturerString(handle, manufacturerString, sizeof(manufacturerString))) {
		std::wcout << "  Manufacturer: " << manufacturerString << std::endl;
	} else {
		std::cout << "Failed to get Manufacturer String." << std::endl;
	}

	// Get Product String
	WCHAR productString[256];
	if (HidD_GetProductString(handle, productString, sizeof(productString))) {
		std::wcout << "  Product Name: " << productString << std::endl;
	} else {
		std::cout << "Failed to get Product String." << std::endl;
	}

	// Get the HIDP_CAPS
	HIDP_CAPS caps;
	PHIDP_PREPARSED_DATA preparsedData;
	if (HidD_GetPreparsedData(handle, &preparsedData) && HidP_GetCaps(preparsedData, &caps)) {
		HidD_FreePreparsedData(preparsedData);
		std::cout << std::format("  InputReportByteLenght: {}\n", caps.InputReportByteLength);
		std::cout << std::format("  OutputReportByteLenght: {}\n", caps.OutputReportByteLength);
		std::cout << std::format("  FeatureReportByteLenght: {}\n", caps.FeatureReportByteLength);
	} else {
		std::cout << "HidD_GetPreparsedData || HidP_GetCaps failed." << std::endl;
		return;
	}

	Buffer buffer(64, 0);

	buffer[0] = 0xF1;
	if (HidD_GetFeature(handle, buffer.data(), (ULONG)buffer.size())) {
		std::cout << "  GetFeature 0xF1:" << std::endl;
		std::cout << std::format("    Hardware revision: {:c}\n", buffer[1]);
		std::cout
			<< std::format("    Firmware revision: {}.{}.{}\n", buffer[2], buffer[3], buffer[4]);
	} else {
		std::cout << "GetFeature 0xF1 failed" << std::endl;
	}
	std::cout << std::endl;
}

void testHapticUnits(HANDLE handle)
{
	// Get the HIDP_CAPS
	HIDP_CAPS caps;
	PHIDP_PREPARSED_DATA preparsedData;
	if (HidD_GetPreparsedData(handle, &preparsedData) && HidP_GetCaps(preparsedData, &caps)) {
		HidD_FreePreparsedData(preparsedData);
	} else {
		std::cout << "HidD_GetPreparsedData || HidP_GetCaps failed." << std::endl;
		return;
	}

	std::cout << "start to send haptic data with lower frequency" << std::endl;
	Buffer buffer(caps.OutputReportByteLength, 0);

	// channel mask const value. if the channel is not mask, then its state will not changed
	constexpr uint8_t CHANNEL0_DATA_MASK = 0x01;
	constexpr uint8_t CHANNEL1_DATA_MASK = 0x02;
	constexpr uint8_t CHANNEL2_DATA_MASK = 0x04;

	buffer[0] = 0x01; // Fixed value: 0x01
	buffer[1] = 0x00; // Fixed value: 0x00
	buffer[2] = CHANNEL0_DATA_MASK | CHANNEL1_DATA_MASK | CHANNEL2_DATA_MASK;

	/*
		// firmware source code will check the mask value like this
		mask = buffer[2];
		if (mask & 0x01) {
			haptics.play(0, buffer[3], buffer[4]);
		}
		if (mask & 0x02) {
			haptics.play(1, buffer[5], buffer[6]);
		}
		if (mask & 0x04) {
			haptics.play(2, buffer[7], buffer[8]);
		}
	*/

	setHapitcType(handle, 0, HapticType::HAPTIC_TYPE_LINEAR_MOTOR);
	setHapitcIntensity(handle, 0, HapticIntensity::HAPTIC_INTENSITY_QUIET);
	setHapitcType(handle, 1, HapticType::HAPTIC_TYPE_RUMBLE_MOTOR);
	setHapitcIntensity(handle, 1, HapticIntensity::HAPTIC_INTENSITY_STRONG);

	HapticType channel0_hapticType = getHapticType(handle, 0);
	HapticIntensity channel0_hapticIntensity = getHapticIntensity(handle, 0);
	HapticType channel1_hapticType = getHapticType(handle, 1);
	HapticIntensity channel1_hapticIntensity = getHapticIntensity(handle, 1);

	for (int i = 0; i <= 100; i += 10) {
		buffer[3] = 5; // channel 0 frequency: 5Hz
		buffer[4] = i; // channel 0 amplitue: 0% ~ 100%
		buffer[5] = 5; // channel 1 frequency: 5Hz
		buffer[6] = i; // channel 1 amplitue: 0% ~ 100%
		buffer[7] = 5; // channel 2 frequency: 5Hz
		buffer[8] = i; // channel 2 amplitue: 0% ~ 100%
		if (WriteFile(handle, buffer.data(), (DWORD)buffer.size(), 0, nullptr) == FALSE) {
			std::cout << "WriteFile failed." << std::endl;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
	}

	std::cout << "start to stop haptic." << std::endl;
	// send amplitude 0 and frequency don't care to stop the haptic
	buffer[3] = 25; // channel 0 frequency: 25Hz
	buffer[4] = 0;	// channel 0 amplitue: 0
	buffer[5] = 25; // channel 1 frequency: 25Hz
	buffer[6] = 0;	// channel 1 amplitue: 0
	buffer[7] = 25; // channel 2 frequency: 25Hz
	buffer[8] = 0;	// channel 2 amplitue: 0
	if (WriteFile(handle, buffer.data(), (DWORD)buffer.size(), 0, nullptr) == FALSE) {
		std::cout << "WriteFile failed." << std::endl;
	}

	std::cout << "start to send haptic data with higher frequency" << std::endl;
	setHapitcIntensity(handle, 0, HapticIntensity::HAPTIC_INTENSITY_STRONG);
	std::this_thread::sleep_for(std::chrono::milliseconds(1000));
	for (int i = 0; i <= 100; i += 10) {
		buffer[3] = 25; // channel 0 frequency: 25Hz
		buffer[4] = i;	// channel 0 amplitue: 0% ~ 100%
		buffer[5] = 25; // channel 1 frequency: 25Hz
		buffer[6] = i;	// channel 1 amplitue: 0% ~ 100%
		buffer[7] = 25; // channel 2 frequency: 25Hz
		buffer[8] = i;	// channel 2 amplitue: 0% ~ 100%
		if (WriteFile(handle, buffer.data(), (DWORD)buffer.size(), 0, nullptr) == FALSE) {
			std::cout << "WriteFile failed." << std::endl;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
	}

	std::cout << "start to stop haptic." << std::endl;
	// send amplitude 0 and frequency don't care to stop the haptic
	buffer[3] = 25; // channel 0 frequency: 25Hz
	buffer[4] = 0;	// channel 0 amplitue: 0
	buffer[5] = 25; // channel 1 frequency: 25Hz
	buffer[6] = 0;	// channel 1 amplitue: 0
	buffer[7] = 25; // channel 2 frequency: 25Hz
	buffer[8] = 0;	// channel 2 amplitue: 0
	if (WriteFile(handle, buffer.data(), (DWORD)buffer.size(), 0, nullptr) == FALSE) {
		std::cout << "WriteFile failed." << std::endl;
	}
}

// Convert separate R,G,B into packed 32-bit RGB color.
// Packed format is always RGB, regardless of LED strand color order.
uint32_t Color(uint8_t r, uint8_t g, uint8_t b)
{
	return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}
// Input a value 0 to 255 to get a color value.
// The colours are a transition r - g - b - back to r.
uint32_t Wheel(uint8_t WheelPos)
{
	if (WheelPos < 85) {
		return Color(WheelPos * 3, 255 - WheelPos * 3, 0);
	} else {
		if (WheelPos < 170) {
			WheelPos -= 85;
			return Color(255 - WheelPos * 3, 0, WheelPos * 3);
		} else {
			WheelPos -= 170;
			return Color(0, WheelPos * 3, 255 - WheelPos * 3);
		}
	}
}

void testRGBLed(HANDLE handle)
{
	std::cout << "testRGBLed" << std::endl;
	int numleds = 20;

	// Get the HIDP_CAPS
	HIDP_CAPS caps;
	PHIDP_PREPARSED_DATA preparsedData;
	if (HidD_GetPreparsedData(handle, &preparsedData) && HidP_GetCaps(preparsedData, &caps)) {
		HidD_FreePreparsedData(preparsedData);
	} else {
		std::cout << "HidD_GetPreparsedData || HidP_GetCaps failed." << std::endl;
		return;
	}

	// Get RGB LED settings: Enabled and LED counts
	Buffer buffer(caps.FeatureReportByteLength, 0);
	buffer[0] = 0xF6;
	if (HidD_GetFeature(handle, buffer.data(), (ULONG)buffer.size())) {
		// buffer[0]: 0xF6, feature report id
		// buffer[1] ~ buffer[4]: mask(4 bytes)
		// buffer[5]: isEnabled
		// buffer[6]: LedCounts
		std::cout << "  GetFeature 0xF6:" << std::endl;
		std::cout << std::format("    Is Powered Enabled: {}\n", buffer[5] ? true : false);
		std::cout << std::format("    LED counts: {}\n", buffer[6]);
	} else {
		std::cout << "GetFeature 0xF6 failed" << std::endl;
	}

	// send RGB LED data
	std::cout << "  start to send RGB Led data (Report ID 0x06)" << std::endl;
	enum LedDataMode {
		LED_DATA_MODE_WRITE_ALL		 = 0x01, // set all led to a same color
		LED_DATA_MODE_WRITE_PARTIAL	 = 0x02,
		LED_DATA_MODE_WRITE_REPEATED = 0x03,
	};
	buffer.resize(caps.OutputReportByteLength);
	std::fill(buffer.begin(), buffer.end(), 0);
	buffer[0] = 0x01; // Fixed value: 0x01
	buffer[1] = 0x06; // Report ID
	buffer[2] = 0x01; // control source: 0x01 means controlled by SimHub. Simnet desktop software
					  // will show "Controlled by Simhub" message.

	// send all to write
	std::cout << "    Set all RGB Led white" << std::endl;
	buffer[3] = LED_DATA_MODE_WRITE_ALL;
	buffer[4] = 0xFF; // Red
	buffer[5] = 0xFF; // Green
	buffer[6] = 0xFF; // Blude
	if (WriteFile(handle, buffer.data(), (DWORD)buffer.size(), 0, nullptr) == FALSE) {
		std::cout << "WriteFile failed." << std::endl;
	}
	std::this_thread::sleep_for(std::chrono::milliseconds(1000));

	// send all to black
	std::cout << "    Set all RGB Led black" << std::endl;
	buffer[3] = LED_DATA_MODE_WRITE_ALL;
	buffer[4] = 0x00; // Red
	buffer[5] = 0x00; // Green
	buffer[6] = 0x00; // Blue
	if (WriteFile(handle, buffer.data(), (DWORD)buffer.size(), 0, nullptr) == FALSE) {
		std::cout << "WriteFile failed." << std::endl;
	}
	std::this_thread::sleep_for(std::chrono::milliseconds(3000));

	// send repeated led data
	std::cout << "    Set RGB Led 10 red, 10 green, 10 blue" << std::endl;
	buffer[3] = LED_DATA_MODE_WRITE_REPEATED;
	buffer[4] = 0;	  // start led
	buffer[5] = 10;	  // num of leds
	buffer[6] = 0xFF; // Red
	buffer[7] = 0x00; // Green
	buffer[8] = 0x00; // Blue
	if (WriteFile(handle, buffer.data(), (DWORD)buffer.size(), 0, nullptr) == FALSE) {
		std::cout << "WriteFile failed." << std::endl;
	}
	buffer[3] = LED_DATA_MODE_WRITE_REPEATED;
	buffer[4] = 10;	  // start led
	buffer[5] = 10;	  // num of leds
	buffer[6] = 0x00; // Red
	buffer[7] = 0xFF; // Green
	buffer[8] = 0x00; // Blue
	if (WriteFile(handle, buffer.data(), (DWORD)buffer.size(), 0, nullptr) == FALSE) {
		std::cout << "WriteFile failed." << std::endl;
	}
	buffer[3] = LED_DATA_MODE_WRITE_REPEATED;
	buffer[4] = 20;	  // start led
	buffer[5] = 10;	  // num of leds
	buffer[6] = 0x00; // Red
	buffer[7] = 0x00; // Green
	buffer[8] = 0xFF; // Blue
	if (WriteFile(handle, buffer.data(), (DWORD)buffer.size(), 0, nullptr) == FALSE) {
		std::cout << "WriteFile failed." << std::endl;
	}
	std::this_thread::sleep_for(std::chrono::milliseconds(3000));

	// set partial led
	std::cout << "    Set raninbow" << std::endl;
	uint8_t startled		   = 0;
	uint8_t maxLedsByOnePacket = (caps.OutputReportByteLength - 6 - 2) / 3;

	buffer[3] = LED_DATA_MODE_WRITE_PARTIAL;
	// rainbow
	uint32_t color;
	for (int i = 0; i < 1000; i++) {
		i++;
		int left	 = numleds;
		int startled = 0;
		do {
			if (left > maxLedsByOnePacket) {
				buffer[4] = startled;			// start led
				buffer[5] = maxLedsByOnePacket; // num of led data sent by this packet
				for (int j = 0; j < maxLedsByOnePacket; j++) {
					color			  = Wheel((i + startled + j) & 0xFF);
					buffer[6 + j * 3] = color & 0xFF;		  // Red
					buffer[7 + j * 3] = (color >> 8) & 0xFF;  // Green
					buffer[8 + j * 3] = (color >> 16) & 0xFF; // Blue
				}
				if (WriteFile(handle, buffer.data(), (DWORD)buffer.size(), 0, nullptr) == FALSE) {
					std::cout << "WriteFile failed." << std::endl;
				}
				left -= maxLedsByOnePacket;
				startled += maxLedsByOnePacket;
			} else {
				buffer[4] = startled; // start led
				buffer[5] = left;	  // num of led data sent by this packet
				for (int j = 0; j < left; j++) {
					color			  = Wheel((i + startled + j) & 0xFF);
					buffer[6 + j * 3] = color & 0xFF;		  // Red
					buffer[7 + j * 3] = (color >> 8) & 0xFF;  // Green
					buffer[8 + j * 3] = (color >> 16) & 0xFF; // Blue
				}
				if (WriteFile(handle, buffer.data(), (DWORD)buffer.size(), 0, nullptr) == FALSE) {
					std::cout << "WriteFile failed." << std::endl;
				}
				left = 0;
			}
		} while (left > 0);
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}


	// send all to black
	std::cout << "    Set all RGB Led black" << std::endl;
	buffer[3] = LED_DATA_MODE_WRITE_ALL;
	buffer[4] = 0x00; // Red
	buffer[5] = 0x00; // Green
	buffer[6] = 0x00; // Blue
	if (WriteFile(handle, buffer.data(), (DWORD)buffer.size(), 0, nullptr) == FALSE) {
		std::cout << "WriteFile failed." << std::endl;
	}
}
