/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "W3DDevice/GameClient/W3DScreenshot.h"
#include "Common/GlobalData.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UASelfTest.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/surfaceclass.h"
#include "WWLib/mpsc_intrusive_queue.h"
#include <stb_image_write.h>

#ifndef _WIN32
#include <thread>
#include <filesystem>

#endif

Int UASelfTest_shot = 0;
Int UASelfTest_series = 0;
Int UASelfTest_every = 5;
Bool UASelfTest_empty = FALSE;

struct ScreenshotThreadData
{
	ScreenshotThreadData()
		: pixelData(nullptr)
	{
	}

	~ScreenshotThreadData()
	{
		delete[] pixelData;
	}

	unsigned char* pixelData; // is owner
	unsigned int width;
	unsigned int height;
	unsigned int pitch;
	bool is16Bit;
	char userDataDirectory[_MAX_PATH];
	char leafname[_MAX_FNAME];
	int quality;
	ScreenshotFormat format;
	char photo[_MAX_PATH] = "";		// UA build: a small picture with its own path, nothing is told about it
	unsigned int photoWidth = 0;
	unsigned int photoHeight = 0;
};

// UA build: the middle of the picture in the shape of the photo, each of its points the mean of what it covers
static bool writePhoto(const ScreenshotThreadData* data, const unsigned char* image)
{
	const unsigned int w = data->photoWidth, h = data->photoHeight;
	const float step = min((float)data->width / w, (float)data->height / h);
	const float left = (data->width - step * w) * 0.5f, top = (data->height - step * h) * 0.5f;
	unsigned char* small_ = new unsigned char[3 * w * h];
	for (unsigned int y = 0; y < h; ++y)
	{
		const unsigned int y0 = min(data->height - 1, (unsigned int)(top + y * step)), y1 = min(data->height, max(y0 + 1, (unsigned int)(top + (y + 1) * step)));
		for (unsigned int x = 0; x < w; ++x)
		{
			const unsigned int x0 = min(data->width - 1, (unsigned int)(left + x * step)), x1 = min(data->width, max(x0 + 1, (unsigned int)(left + (x + 1) * step)));
			unsigned int sum[3] = { 0, 0, 0 };
			for (unsigned int v = y0; v < y1; ++v)
				for (unsigned int u = x0; u < x1; ++u)
					for (int c = 0; c < 3; ++c)
						sum[c] += image[3 * (u + v * data->width) + c];
			for (int c = 0; c < 3; ++c)
				small_[3 * (x + y * w) + c] = (unsigned char)(sum[c] / ((y1 - y0) * (x1 - x0)));
		}
	}
	const bool good = stbi_write_jpg(data->photo, w, h, 3, small_, data->quality) != 0;
	delete[] small_;
	return good;
}

// TheInGameUI is not thread safe, so the screenshot threads cannot show the success message
// themselves. Each thread pushes the written filename onto this queue and the main thread
// shows all pending messages in W3D_UpdateScreenshotMessages, so no message is lost when
// multiple screenshot threads finish within the same frame.
struct ScreenshotWrittenMessage
{
	ScreenshotWrittenMessage* next;
	char leafname[_MAX_FNAME];
};
static MPSCIntrusiveQueue<ScreenshotWrittenMessage> s_screenshotWrittenQueue;

#ifdef _WIN32
static DWORD WINAPI screenshotThreadFunc(LPVOID param)
{
	ScreenshotThreadData* data = static_cast<ScreenshotThreadData*>(param);
#else
static void screenshotThreadFunc(ScreenshotThreadData* data)
{
#endif

	// TheSuperHackers @feature bobtista 08/07/2026 Save screenshots into a Screenshots subfolder
	// to keep the user data root folder tidy.
	char pathname[_MAX_PATH];
	strlcpy(pathname, data->userDataDirectory, ARRAY_SIZE(pathname));
	strlcat(pathname, "Screenshots\\", ARRAY_SIZE(pathname));
	if (data->photo[0] == 0)
	{
#ifdef _WIN32
		CreateDirectory(pathname, nullptr);
#else
		std::error_code ec;
		std::filesystem::create_directory(pathname, ec);
#endif
	}
	strlcat(pathname, data->leafname, ARRAY_SIZE(pathname));

	const unsigned int width = data->width;
	const unsigned int height = data->height;

	// Convert to R8G8B8 for stb_image_write.
	unsigned char* image = new unsigned char[3 * width * height];

	if (!data->is16Bit)
	{
		// Convert A8R8G8B8/X8R8G8B8 to R8G8B8
		for (unsigned int y = 0; y < height; ++y)
		{
			const unsigned char* srcLine = data->pixelData + y * data->pitch;
			for (unsigned int x = 0; x < width; ++x)
			{
				unsigned int argb;
				memcpy(&argb, srcLine + x * sizeof(argb), sizeof(argb));
				const unsigned int index = 3 * (x + y * width);
				image[index + 0] = (unsigned char)(argb >> 16); // r
				image[index + 1] = (unsigned char)(argb >> 8);  // g
				image[index + 2] = (unsigned char)(argb >> 0);  // b
			}
		}
	}
	else
	{
		// Convert R5G6B5 to R8G8B8
		for (unsigned int y = 0; y < height; ++y)
		{
			const unsigned char* srcLine = data->pixelData + y * data->pitch;
			for (unsigned int x = 0; x < width; ++x)
			{
				unsigned short rgb;
				memcpy(&rgb, srcLine + x * sizeof(rgb), sizeof(rgb));
				const unsigned int index = 3 * (x + y * width);
				image[index + 0] = (unsigned char)((rgb & 0xF800) >> 8); // r
				image[index + 1] = (unsigned char)((rgb & 0x07E0) >> 3); // g
				image[index + 2] = (unsigned char)((rgb & 0x001F) << 3); // b
			}
		}
	}

	if (data->photo[0] != 0)
	{
		const bool good = writePhoto(data, image);
		if (!good)
		{
			DEBUG_LOG(("Failed to write photo %s", data->photo));
		}
		delete[] image;
		delete data;
#ifdef _WIN32
		return good;
#else
		return;
#endif
	}

	int success = 0;
	switch (data->format)
	{
		case SCREENSHOT_JPEG:
			success = stbi_write_jpg(pathname, width, height, 3, image, data->quality);
			break;
		case SCREENSHOT_PNG:
			success = stbi_write_png(pathname, width, height, 3, image, width * 3);
			break;
	}

	if (success)
	{
		ScreenshotWrittenMessage* message = new ScreenshotWrittenMessage;
		strlcpy(message->leafname, data->leafname, ARRAY_SIZE(message->leafname));
		s_screenshotWrittenQueue.Push(message);
	}
	else
	{
		DEBUG_LOG(("Failed to write screenshot %s", pathname));
	}

	delete[] image;
	delete data;

#ifdef _WIN32
	return success;
#endif
}

void W3D_UpdateScreenshotMessages()
{
	ScreenshotWrittenMessage* message = s_screenshotWrittenQueue.Flush();
	while (message != nullptr)
	{
		UnicodeString ufileName;
		ufileName.translate(message->leafname);
		if (!UASelfTest_on())		// its pictures come one after another, the note would lie on the next
			TheInGameUI->message(TheGameText->fetch("GUI:ScreenCapture"), ufileName.str());
		ScreenshotWrittenMessage* next = message->next;
		delete message;
		message = next;
	}
}

static Bool takePicture(ScreenshotFormat format, Int jpegQuality, const char* photo, Int photoWidth, Int photoHeight);

void W3D_TakeCompressedScreenshot(ScreenshotFormat format, Int jpegQuality)
{
	takePicture(format, jpegQuality, nullptr, 0, 0);
}

Bool W3D_SavePhoto(const char* path, Int width, Int height)
{
	return takePicture(SCREENSHOT_JPEG, 88, path, width, height);
}

static Bool takePicture(ScreenshotFormat format, Int jpegQuality, const char* photo, Int photoWidth, Int photoHeight)
{
	static constexpr const char* const ScreenshotFormatExtensions[] = { "jpg", "png" };
	static_assert(ARRAY_SIZE(ScreenshotFormatExtensions) == SCREENSHOT_FORMAT_COUNT, "Incorrect array size");

	// The filename is created here so the timestamp matches the capture time.
	char leafname[_MAX_FNAME];
	const char* extension = ScreenshotFormatExtensions[format];

	SYSTEMTIME st;
	GetLocalTime(&st);
	sprintf(leafname, "sshot_%04d%02d%02d_%02d%02d%02d_%03d.%s",
		st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, extension);
	if (UASelfTest_shot > 0)
		sprintf(leafname, "test%02d.%s", UASelfTest_shot, extension);

	// TheSuperHackers @bugfix xezon 21/05/2025 Get the back buffer and create a copy of the surface.
	// Originally this code took the front buffer and tried to lock it. This does not work when the
	// render view clips outside the desktop boundaries. It crashed the game.
	SurfaceClass* surface = DX8Wrapper::_Get_DX8_Back_Buffer();
	SurfaceClass::SurfaceDescription surfaceDesc;
	surface->Get_Description(surfaceDesc);

	// TheSuperHackers @bugfix bobtista 08/07/2026 Support the 16 bit back buffer format that the
	// game uses when running in 16 bit color mode. Reading it with the 32 bit stride read garbage.
	const bool is32Bit = surfaceDesc.Format == WW3D_FORMAT_A8R8G8B8 || surfaceDesc.Format == WW3D_FORMAT_X8R8G8B8;
	const bool is16Bit = surfaceDesc.Format == WW3D_FORMAT_R5G6B5;

	if (!is32Bit && !is16Bit)
	{
		DEBUG_LOG(("Screenshot does not support back buffer format %d", (int)surfaceDesc.Format));
		surface->Release_Ref();
		return FALSE;
	}

	SurfaceClass* surfaceCopy = NEW_REF(SurfaceClass, (surfaceDesc.Width, surfaceDesc.Height, surfaceDesc.Format));
	DX8Wrapper::_Copy_DX8_Rects(surface->Peek_D3D_Surface(), nullptr, 0, surfaceCopy->Peek_D3D_Surface(), nullptr);

	surface->Release_Ref();
	surface = nullptr;

	struct Rect
	{
		int Pitch;
		void* pBits;
	} lrect;

	lrect.pBits = surfaceCopy->Lock(&lrect.Pitch);
	if (lrect.pBits == nullptr)
	{
		surfaceCopy->Release_Ref();
		return FALSE;
	}

	if (photo != nullptr)
	{
		UAPhotoLight light;
		for (UnsignedInt y = 0; y < surfaceDesc.Height; y += 24)
		{
			const unsigned char* row = static_cast<const unsigned char*>(lrect.pBits) + y * lrect.Pitch;
			for (UnsignedInt x = 0; x < surfaceDesc.Width; x += 24)
			{
				if (is32Bit)
				{
					light.add(row[x * 4 + 2], row[x * 4 + 1], row[x * 4]);
				}
				else
				{
					const Int c = row[x * 2] | (row[x * 2 + 1] << 8);
					light.add((c >> 11) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3);
				}
			}
		}
		if (!light.good())
		{
			surfaceCopy->Unlock();
			surfaceCopy->Release_Ref();
			return FALSE;
		}
	}

	ScreenshotThreadData* threadData = new ScreenshotThreadData();
	threadData->width = surfaceDesc.Width;
	threadData->height = surfaceDesc.Height;
	threadData->pitch = lrect.Pitch;
	threadData->is16Bit = is16Bit;
	threadData->quality = jpegQuality;
	threadData->format = format;
	strlcpy(threadData->userDataDirectory, TheGlobalData->getPath_UserData().str(), ARRAY_SIZE(threadData->userDataDirectory));
	strlcpy(threadData->leafname, leafname, ARRAY_SIZE(threadData->leafname));

	if (photo != nullptr)
	{
		strlcpy(threadData->photo, photo, ARRAY_SIZE(threadData->photo));
		threadData->photoWidth = photoWidth;
		threadData->photoHeight = photoHeight;
	}

	// Copy the locked surface with a single memcpy, including any row padding. The pixel
	// conversion and all file operations are done on the screenshot thread to keep the
	// main thread cheap.
	threadData->pixelData = new unsigned char[threadData->pitch * threadData->height];
	memcpy(threadData->pixelData, lrect.pBits, threadData->pitch * threadData->height);

	surfaceCopy->Unlock();
	surfaceCopy->Release_Ref();
	surfaceCopy = nullptr;

#ifdef _WIN32
	const HANDLE hThread = CreateThread(nullptr, 0, screenshotThreadFunc, threadData, 0, nullptr);
	if (hThread)
	{
		CloseHandle(hThread);
	}
	else
	{
		delete threadData;
	}
#else
	std::thread t(screenshotThreadFunc, threadData);
	t.detach();
#endif
	return TRUE;
}
