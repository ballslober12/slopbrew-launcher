ok so thats slopbrew launcher to run unsigned apps using this slopbrew launcher uhhh the controls is like up/down is listing the apps left is dumping memory and ok is running the app 

i used ai for this idk how to use directfb😔 




making the app 


you need the sdk from somewhere in the lg open source and yes when u compiled your app make a folder with directories like this

/mnt/usb1/Drive1/homebrew/
├── your_app/
│   ├── manifest.xml
│   ├── your_app_executable
│   └── icon.png (64x64)

in the xml this should look like this 


<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<app_content>
    <app_ver>1.0</app_ver>
    <file_name>your_app</file_name>
    <icon>icon.png</icon>
    <alias>Your App</alias>
    <title>Your App</title>
    <description>Your app description</description>
</app_content> 






its may have some errors so if there any errors issue that 
