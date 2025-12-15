#!/usr/bin/env python3
"""
Создает простую иконку favicon.ico и конвертирует её в C массив байтов
"""
try:
    from PIL import Image, ImageDraw
    HAS_PIL = True
except ImportError:
    HAS_PIL = False
    print("PIL/Pillow not available, creating minimal ICO manually")

def create_favicon_ico():
    """Создает простую иконку 16x16 с символом 'E' (ESP32)"""
    if HAS_PIL:
        # Создаем изображение 16x16
        img = Image.new('RGBA', (16, 16), (0, 0, 0, 0))
        draw = ImageDraw.Draw(img)
        
        # Фон - синий градиент
        draw.rectangle([0, 0, 15, 15], fill=(0x66, 0x7e, 0xea, 255))
        
        # Рисуем букву 'E' белым цветом
        # Вертикальная линия
        draw.rectangle([3, 2, 4, 13], fill=(255, 255, 255, 255))
        # Верхняя горизонтальная
        draw.rectangle([3, 2, 11, 3], fill=(255, 255, 255, 255))
        # Средняя горизонтальная
        draw.rectangle([3, 7, 9, 8], fill=(255, 255, 255, 255))
        # Нижняя горизонтальная
        draw.rectangle([3, 12, 11, 13], fill=(255, 255, 255, 255))
        
        # Сохраняем как ICO
        img.save('favicon.ico', format='ICO', sizes=[(16, 16)])
        print("Created favicon.ico using PIL")
    else:
        # Минимальный ICO файл вручную (16x16, 32-bit RGBA)
        # ICO заголовок
        ico_data = bytearray()
        
        # ICO file header
        ico_data.extend([0x00, 0x00])  # Reserved
        ico_data.extend([0x01, 0x00])  # Type (1 = ICO)
        ico_data.extend([0x01, 0x00])  # Number of images
        
        # Image directory entry
        ico_data.extend([0x10])        # Width (16)
        ico_data.extend([0x10])        # Height (16)
        ico_data.extend([0x00])        # Color palette
        ico_data.extend([0x00])        # Reserved
        ico_data.extend([0x01, 0x00])  # Color planes
        ico_data.extend([0x20, 0x00])  # Bits per pixel (32)
        
        # Image data size (16*16*4 + 40 = 1024 + 40 = 1064 bytes)
        image_size = 16 * 16 * 4 + 40
        ico_data.extend(image_size.to_bytes(4, 'little'))
        
        # Offset to image data
        ico_data.extend([0x16, 0x00, 0x00, 0x00])  # 22 bytes (header + directory)
        
        # BITMAPINFOHEADER (40 bytes)
        ico_data.extend([0x28, 0x00, 0x00, 0x00])  # Size (40)
        ico_data.extend([0x10, 0x00, 0x00, 0x00])  # Width (16)
        ico_data.extend([0x20, 0x00, 0x00, 0x00])  # Height (32 = 16*2, для ICO)
        ico_data.extend([0x01, 0x00])              # Planes
        ico_data.extend([0x20, 0x00])              # Bits per pixel (32)
        ico_data.extend([0x00, 0x00, 0x00, 0x00])  # Compression
        ico_data.extend([0x00, 0x04, 0x00, 0x00])  # Image size (1024)
        ico_data.extend([0x00, 0x00, 0x00, 0x00])  # X pixels per meter
        ico_data.extend([0x00, 0x00, 0x00, 0x00])  # Y pixels per meter
        ico_data.extend([0x00, 0x00, 0x00, 0x00])  # Colors used
        ico_data.extend([0x00, 0x00, 0x00, 0x00])  # Important colors
        
        # Pixel data (16x16, BGRA format, bottom-up)
        # Синий фон с белой буквой E
        for y in range(15, -1, -1):  # ICO хранит изображение снизу вверх
            for x in range(16):
                # Определяем цвет пикселя для буквы E
                is_letter = False
                if x >= 3 and x <= 4 and y >= 2 and y <= 13:  # Вертикальная линия
                    is_letter = True
                elif y >= 2 and y <= 3 and x >= 3 and x <= 11:  # Верхняя
                    is_letter = True
                elif y >= 7 and y <= 8 and x >= 3 and x <= 9:   # Средняя
                    is_letter = True
                elif y >= 12 and y <= 13 and x >= 3 and x <= 11:  # Нижняя
                    is_letter = True
                
                if is_letter:
                    # Белый цвет
                    ico_data.extend([0xFF, 0xFF, 0xFF, 0xFF])  # BGRA
                else:
                    # Синий цвет (#667eea)
                    ico_data.extend([0xEA, 0x7E, 0x66, 0xFF])  # BGRA
        
        with open('favicon.ico', 'wb') as f:
            f.write(ico_data)
        
        print("Created favicon.ico manually (minimal ICO format)")

def convert_to_c_array():
    """Конвертирует favicon.ico в C массив байтов"""
    try:
        with open('favicon.ico', 'rb') as f:
            ico_data = f.read()
    except FileNotFoundError:
        print("Error: favicon.ico not found")
        return
    
    # Создаем C файл
    c_content = '''// Auto-generated favicon.ico data
#include <stddef.h>

const unsigned char favicon_ico[] = {
'''
    
    # Добавляем байты в виде массива
    for i, byte in enumerate(ico_data):
        if i > 0:
            c_content += ','
        if i % 16 == 0:
            c_content += '\n    '
        c_content += f'0x{byte:02x}'
    
    c_content += f'''
}};

const size_t favicon_ico_len = {len(ico_data)};
'''
    
    with open('favicon.c', 'w') as f:
        f.write(c_content)
    
    print(f'Converted favicon.ico to favicon.c ({len(ico_data)} bytes)')

if __name__ == '__main__':
    create_favicon_ico()
    convert_to_c_array()

