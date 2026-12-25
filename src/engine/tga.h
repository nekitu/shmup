#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <fstream>
#include <vector>

/*!
* @file tga.hpp
* @brief All C++ library functional.
*/

namespace tga
{

	template <typename Type>
	static void ReadPixel8(Type*& Buffer, Type& Red)
	{
		Red = *Buffer++;
	}

	template <typename Type>
	static void ReadPixel24(Type*& Buffer, Type& Red, Type& Green, Type& Blue)
	{
		Blue = *Buffer++;
		Green = *Buffer++;
		Red = *Buffer++;
	}

	template <typename Type>
	static void ReadPixel32(Type*& Buffer, Type& Red, Type& Green, Type& Blue, Type& Alpha)
	{
		Blue = *Buffer++;
		Green = *Buffer++;
		Red = *Buffer++;
		Alpha = *Buffer++;
	}

	template <typename Type>
	static void WritePixel8(Type*& Buffer, Type Red)
	{
		*Buffer++ = Red;
	}

	template <typename Type>
	static void WritePixel24(Type*& Buffer, Type Red, Type Green, Type Blue)
	{
		*Buffer++ = Red;
		*Buffer++ = Green;
		*Buffer++ = Blue;
	}

	template <typename Type>
	static void WritePixel32(Type*& Buffer, Type Red, Type Green, Type Blue, Type Alpha)
	{
		*Buffer++ = Red;
		*Buffer++ = Green;
		*Buffer++ = Blue;
		*Buffer++ = Alpha;
	}

	/*
	* @brief Format of loaded image.
	*/
	enum class ImageFormat
	{
		Monochrome,
		RGB,
		RGBA,
		Undefined
	};

	/**
	* @brief Main TGA class.
	*
	* **Destructor deletes data. Pointer obtained with 'GetData' invalidates after destructing TGA object.** 
	*
	* # Examples
	*
	* ```cpp
	* #include "tga.hpp"
	* 
	* tga::TGA tga;
	* if (!tga.Load("image.tga")) error();
	*
	* uint8_t* Data = tga.GetData();
	* uint64_t Size = tga.GetSize();
	* uint32_t Width = tga.GetWidth();
	* uint32_t Height = tga.GetHeight();
	* tga::ImageFormat Format = tga.GetFormat();
	* ```
	*/
	class TGA
	{
	private:
		struct Header
		{
			uint8_t IDLength;
			uint8_t ColorMapType;
			uint8_t ImageType;

			uint16_t ColorMapOrigin;
			uint16_t ColorMapLength;
			uint8_t  ColorMapEntrySize;

			uint16_t XOrigin;
			uint16_t YOrigin;
			uint16_t Width;
			uint16_t Height;
			uint8_t  Bits;
			uint8_t  ImageDescriptor;
		};
	private:
		uint8_t* ColorPalette = nullptr;
		uint8_t* IndexedData = nullptr;
		uint8_t* Data = nullptr;
		uint64_t Size;
		uint32_t Width;
		uint32_t Height;
		ImageFormat Format;
		int Bpp;
		int ColorMapLength;
	private:
		template <typename Type>
		void RGBPaletted(Type* InBuffer, uint8_t* ColorMap, uint8_t* OutBuffer, size_t Size);

		template <typename Type>
		void RGBAPaletted(Type* InBuffer, uint8_t* ColorMap, uint8_t* OutBuffer, size_t Size);

		void RGBCompressed(uint8_t* InBuffer, size_t InSize, uint8_t* OutBuffer, size_t Size);
		void RGBACompressed(uint8_t* InBuffer, size_t InSize, uint8_t* OutBuffer, size_t Size);
		void MonochromeCompressed(uint8_t* InBuffer, size_t InSize, uint8_t* OutBuffer, size_t Size);
	public:
		TGA() : Data(nullptr), Size(0), Width(0), Height(0), Format(ImageFormat::Undefined) {}

		int GetBpp() const { return Bpp; }
		int GetColorPaletteLength() const { return ColorMapLength; }
		uint8_t* GetColorPalette() const { return ColorPalette; }
		uint8_t* GetIndexedData() const { return IndexedData; }
		uint8_t* GetData() const { return Data; }
		uint64_t GetSize() const { return Size; }
		uint32_t GetWidth() const { return Width; }
		uint32_t GetHeight() const { return Height; }
		ImageFormat GetFormat() const { return Format; }

		void Clear()
		{
			delete[] ColorPalette;
			delete[] IndexedData;
			delete[] Data;
			ColorPalette = nullptr;
			IndexedData = nullptr;
			Data = nullptr;
			ColorMapLength = 0;
			Bpp = 0;
			Size = 0;
			Width = 0;
			Height = 0;
			Format = ImageFormat::Undefined;
		}

		/**
		* @brief Loads image.
		*
		* **This function clears data i.e. invalidates data pointer.**
		*
		* @param Filename Image filename.
		* @return true if success, otherwise false.
		*/
		bool Load(const std::string& Filename);

		~TGA()
		{
			Clear();
		}
	};

	template <typename Type>
	void TGA::RGBPaletted(Type* InBuffer, uint8_t* ColorMap, uint8_t* OutBuffer, size_t Size)
	{
		const int PixelSize = 3;
		Type Index;
		uint8_t Red, Green, Blue;
		uint8_t* ColorMapPtr;

		for (size_t i = 0; i < Size; i++)
		{
			Index = InBuffer[i];

			if ((size_t)Index >= (size_t)ColorMapLength)
			{
				WritePixel24(OutBuffer, (uint8_t)0, (uint8_t)0, (uint8_t)0);
				continue;
			}

			ColorMapPtr = &ColorMap[Index * PixelSize];

			ReadPixel24(ColorMapPtr, Red, Green, Blue);
			WritePixel24(OutBuffer, Red, Green, Blue);
		}
	}

	template <typename Type>
	void TGA::RGBAPaletted(Type* InBuffer, uint8_t* ColorMap, uint8_t* OutBuffer, size_t Size)
	{
		const int PixelSize = 4;
		Type Index;
		uint8_t Red, Green, Blue, Alpha;
		uint8_t* ColorMapPtr;

		for (size_t i = 0; i < Size; i++)
		{
			Index = InBuffer[i];

			if ((size_t)Index >= (size_t)ColorMapLength)
			{
				WritePixel32(OutBuffer, (uint8_t)0, (uint8_t)0, (uint8_t)0, (uint8_t)0);
				continue;
			}

			ColorMapPtr = &ColorMap[Index * PixelSize];

			ReadPixel32(ColorMapPtr, Red, Green, Blue, Alpha);
			WritePixel32(OutBuffer, Red, Green, Blue, Alpha);
		}
	}

	void TGA::MonochromeCompressed(uint8_t* InBuffer, size_t InSize, uint8_t* OutBuffer, size_t Size)
	{
		uint8_t Header;
		uint8_t Red;
		size_t i, j, PixelCount, inPos = 0;

		for (i = 0; i < Size; )
		{
			if (inPos >= InSize)
				break;

			Header = InBuffer[inPos++];
			PixelCount = (Header & 0x7F) + 1;

			if (PixelCount > Size - i)
				break;

			if (Header & 0x80)
			{
				if (inPos >= InSize)
					break;

				Red = InBuffer[inPos++];

				for (j = 0; j < PixelCount; j++)
				{
					WritePixel8(OutBuffer, Red);
				}

				i += PixelCount;
			}
			else
			{
				if (PixelCount > InSize - inPos)
					break;

				for (j = 0; j < PixelCount; j++)
				{
					Red = InBuffer[inPos++];
					WritePixel8(OutBuffer, Red);
				}

				i += PixelCount;
			}
		}
	}

	void TGA::RGBCompressed(uint8_t* InBuffer, size_t InSize, uint8_t* OutBuffer, size_t Size)
	{
		uint8_t Header;
		uint8_t Red, Green, Blue;
		size_t i, j, PixelCount, inPos = 0;

		for (i = 0; i < Size; )
		{
			if (inPos >= InSize)
				break;

			Header = InBuffer[inPos++];
			PixelCount = (Header & 0x7F) + 1;

			if (PixelCount > Size - i)
				break;

			if (Header & 0x80)
			{
				if (InSize - inPos < 3)
					break;

				Red = InBuffer[inPos++];
				Green = InBuffer[inPos++];
				Blue = InBuffer[inPos++];

				for (j = 0; j < PixelCount; j++)
				{
					WritePixel24(OutBuffer, Red, Green, Blue);
				}

				i += PixelCount;
			}
			else
			{
				if (PixelCount > (InSize - inPos) / 3)
					break;

				for (j = 0; j < PixelCount; j++)
				{
					Red = InBuffer[inPos++];
					Green = InBuffer[inPos++];
					Blue = InBuffer[inPos++];
					WritePixel24(OutBuffer, Red, Green, Blue);
				}

				i += PixelCount;
			}
		}
	}

	void TGA::RGBACompressed(uint8_t* InBuffer, size_t InSize, uint8_t* OutBuffer, size_t Size)
	{
		uint8_t Header;
		uint8_t Red, Green, Blue, Alpha;
		size_t i, j, PixelCount, inPos = 0;

		for (i = 0; i < Size; )
		{
			if (inPos >= InSize)
				break;

			Header = InBuffer[inPos++];
			PixelCount = (Header & 0x7F) + 1;

			if (PixelCount > Size - i)
				break;

			if (Header & 0x80)
			{
				if (InSize - inPos < 4)
					break;

				Red = InBuffer[inPos++];
				Green = InBuffer[inPos++];
				Blue = InBuffer[inPos++];
				Alpha = InBuffer[inPos++];

				for (j = 0; j < PixelCount; j++)
				{
					WritePixel32(OutBuffer, Red, Green, Blue, Alpha);
				}

				i += PixelCount;
			}
			else
			{
				if (PixelCount > (InSize - inPos) / 4)
					break;

				for (j = 0; j < PixelCount; j++)
				{
					Red = InBuffer[inPos++];
					Green = InBuffer[inPos++];
					Blue = InBuffer[inPos++];
					Alpha = InBuffer[inPos++];
					WritePixel32(OutBuffer, Red, Green, Blue, Alpha);
				}

				i += PixelCount;
			}
		}
	}

	bool TGA::Load(const std::string& Filename)
	{
		Clear();

		std::ifstream File(Filename, std::ios::binary);
		if (!File.is_open())
			return false;

		Header Head = {};
		File.seekg(0, std::ios_base::end);
		auto endPos = File.tellg();

		if (endPos == (std::streampos)-1)
			return false;

		size_t FileSize = (size_t)(std::streamoff)endPos;

		if (FileSize < 18)
			return false;

		File.seekg(0, std::ios_base::beg);

		File.read((char*)&Head.IDLength, sizeof(Head.IDLength));
		File.read((char*)&Head.ColorMapType, sizeof(Head.ColorMapType));
		File.read((char*)&Head.ImageType, sizeof(Head.ImageType));
		File.read((char*)&Head.ColorMapOrigin, sizeof(Head.ColorMapOrigin));
		File.read((char*)&Head.ColorMapLength, sizeof(Head.ColorMapLength));
		File.read((char*)&Head.ColorMapEntrySize, sizeof(Head.ColorMapEntrySize));
		File.read((char*)&Head.XOrigin, sizeof(Head.XOrigin));
		File.read((char*)&Head.YOrigin, sizeof(Head.YOrigin));
		File.read((char*)&Head.Width, sizeof(Head.Width));
		File.read((char*)&Head.Height, sizeof(Head.Height));
		File.read((char*)&Head.Bits, sizeof(Head.Bits));
		File.read((char*)&Head.ImageDescriptor, sizeof(Head.ImageDescriptor));

		if (!File || Head.Width == 0 || Head.Height == 0)
			return false;

		if (Head.ColorMapType > 1)
			return false;

		std::vector<uint8_t> Descriptor(Head.IDLength);

		if (Head.IDLength && !File.read((char*)Descriptor.data(), Head.IDLength))
			return false;

		size_t ColorMapElementSize = Head.ColorMapEntrySize / 8;
		size_t ColorMapSize = (size_t)Head.ColorMapLength * ColorMapElementSize;
		std::vector<uint8_t> ColorMap(ColorMapSize);

		if (Head.ColorMapType == 1)
		{
			if (ColorMapElementSize == 0 || ColorMapSize == 0 || !File.read((char*)ColorMap.data(), ColorMapSize))
				return false;
		}

		size_t DataOffset = 18 + Head.IDLength + (Head.ColorMapType == 1 ? ColorMapSize : 0);

		if (DataOffset > FileSize)
			return false;

		size_t DataSize = FileSize - DataOffset;
		std::vector<uint8_t> Buffer(DataSize);

		if (DataSize && !File.read((char*)Buffer.data(), DataSize))
			return false;

		size_t PixelCount = (size_t)Head.Width * Head.Height;

		if (PixelCount / Head.Width != Head.Height)
			return false;

		size_t PixelSize = Head.Bits / 8;

		if (PixelSize == 0)
			return false;

		if (PixelCount > std::numeric_limits<size_t>::max() / (PixelSize > ColorMapElementSize ? PixelSize : ColorMapElementSize))
			return false;

		size_t ImageSize = PixelCount * PixelSize;
		bool success = true;
		Format = ImageFormat::Undefined;
		Bpp = Head.Bits;
		ColorMapLength = Head.ColorMapLength;

		switch (Head.ImageType)
		{
		case 0: // No Image
			ImageSize = 0;
			break;
		case 1: // Uncompressed paletted
		{
			if (Head.ColorMapType != 1 || (Head.Bits != 8 && Head.Bits != 16)
				|| (ColorMapElementSize != 3 && ColorMapElementSize != 4)
				|| Buffer.size() < PixelCount * PixelSize)
			{
				success = false;
				break;
			}

			ImageSize = PixelCount * ColorMapElementSize;
			Data = new uint8_t[ImageSize];
			memset(Data, 0, ImageSize);
			ColorPalette = new uint8_t[ColorMapSize];
			memcpy(ColorPalette, ColorMap.data(), ColorMapSize);
			ColorMapLength = Head.ColorMapLength;

			if (Head.Bits == 8)
			{
				if (ColorMapElementSize == 3)
					RGBPaletted((uint8_t*)Buffer.data(), ColorMap.data(), Data, PixelCount);
				else
					RGBAPaletted((uint8_t*)Buffer.data(), ColorMap.data(), Data, PixelCount);
			}
			else
			{
				if (ColorMapElementSize == 3)
					RGBPaletted((uint16_t*)Buffer.data(), ColorMap.data(), Data, PixelCount);
				else
					RGBAPaletted((uint16_t*)Buffer.data(), ColorMap.data(), Data, PixelCount);
			}

			IndexedData = new uint8_t[PixelCount * PixelSize];
			memcpy(IndexedData, Buffer.data(), PixelCount * PixelSize);
			Format = ColorMapElementSize == 3 ? ImageFormat::RGB : ImageFormat::RGBA;
			break;
		}
		case 2: // Uncompressed TrueColor
		{
			if ((Head.Bits != 24 && Head.Bits != 32) || Buffer.size() < ImageSize)
			{
				success = false;
				break;
			}

			Data = new uint8_t[ImageSize];
			std::copy(&Buffer[0], &Buffer[ImageSize], &Data[0]);

			for (size_t i = 0; i < ImageSize; i += PixelSize)
			{
				std::swap(Data[i], Data[i + 2]);
			}

			Format = Head.Bits == 24 ? ImageFormat::RGB : ImageFormat::RGBA;
			break;
		}

		case 3: // Uncompressed Monochrome
		{
			if (Head.Bits != 8 || Buffer.size() < ImageSize)
			{
				success = false;
				break;
			}

			Data = new uint8_t[ImageSize];
			std::copy(&Buffer[0], &Buffer[ImageSize], &Data[0]);
			Format = ImageFormat::Monochrome;
			break;
		}

		case 9: // Compressed paletted is not implemented
			success = false;
			break;
		case 10: // Compressed TrueColor
		{
			if ((Head.Bits != 24 && Head.Bits != 32) || Buffer.empty())
			{
				success = false;
				break;
			}

			Data = new uint8_t[ImageSize];
			memset(Data, 0, ImageSize);

			if (Head.Bits == 24)
				RGBCompressed(Buffer.data(), Buffer.size(), Data, PixelCount);
			else
				RGBACompressed(Buffer.data(), Buffer.size(), Data, PixelCount);

			Format = Head.Bits == 24 ? ImageFormat::RGB : ImageFormat::RGBA;
			break;
		}

		case 11: // Compressed Monochrome
		{
			if (Head.Bits != 8 || Buffer.empty())
			{
				success = false;
				break;
			}

			Data = new uint8_t[ImageSize];
			memset(Data, 0, ImageSize);
			MonochromeCompressed(Buffer.data(), Buffer.size(), Data, PixelCount);
			Format = ImageFormat::Monochrome;
			break;
		}

		default:
			success = false;
			break;
		}

		if (!success)
		{
			Clear();
			return false;
		}

		Bpp = Head.Bits;
		ColorMapLength = Head.ColorMapLength;
		Width = Head.Width;
		Height = Head.Height;
		Size = ImageSize;

		return true;
	}

}


