from PIL import Image, ImageDraw, ImageFont
import os
import qrcode


WIDTH = 400
HEIGHT = 270


BASE_DIR = os.path.dirname(__file__)


FONT_PATH = os.path.join(
    BASE_DIR,
    "fonts",
    "STXINWEI.TTF"
)


OUTPUT_DIR = "output"



def generate_bitmap(elements):


    os.makedirs(
        OUTPUT_DIR,
        exist_ok=True
    )


    # 白底

    img = Image.new(
        "1",
        (
            WIDTH,
            HEIGHT
        ),
        1
    )


    draw = ImageDraw.Draw(
        img
    )



    for item in elements:


        t = item["type"]



        #================
        # 文字
        #================

        if t=="text":


            font_size = item.get(
                "size",
                40
            )


            font = ImageFont.truetype(
                FONT_PATH,
                font_size
            )


            draw.text(
                (
                    item["x"],
                    item["y"]
                ),

                item["text"],

                font=font,

                fill=0
            )




        #================
        # 图片
        #================


        elif t=="image":


            path=item["path"]


            if os.path.exists(path):


                image=Image.open(
                    path
                )


                image=image.convert(
                    "1"
                )


                w=item.get(
                    "width",
                    image.width
                )


                h=item.get(
                    "height",
                    image.height
                )


                image=image.resize(
                    (
                    w,
                    h
                    )
                )


                img.paste(
                    image,
                    (
                    item["x"],
                    item["y"]
                    )
                )






        #================
        # 二维码
        #================


        elif t=="qrcode":



            qr=qrcode.QRCode(
                version=1,
                box_size=4,
                border=0
            )


            qr.add_data(
                item["text"]
            )


            qr.make(
                fit=True
            )


            qr_img=qr.make_image(
                fill_color="black",
                back_color="white"
            )


            qr_img=qr_img.convert(
                "1"
            )



            size=item.get(
                "size",
                80
            )


            qr_img=qr_img.resize(
                (
                size,
                size
                )
            )


            img.paste(
                qr_img,
                (
                item["x"],
                item["y"]
                )
            )





    # 保存预览

    img.save(
        OUTPUT_DIR+"/content.png"
    )



    #================
    # bitmap
    #================


    bitmap=[]


    byte=0

    count=0



    for y in range(
        HEIGHT
    ):

        for x in range(
            WIDTH
        ):


            pixel=img.getpixel(
                (
                x,
                y
                )
            )


            bit=1 if pixel==0 else 0


            byte=(byte<<1)|bit


            count+=1



            if count==8:


                bitmap.append(
                    byte
                )


                byte=0

                count=0



    if count:

        byte <<= (
            8-count
        )

        bitmap.append(
            byte
        )




    with open(
        OUTPUT_DIR+"/content.bin",
        "wb"
    ) as f:


        f.write(
            bytes(bitmap)
        )



    print(
        "bitmap生成:",
        len(bitmap),
        "bytes"
    )



    return True