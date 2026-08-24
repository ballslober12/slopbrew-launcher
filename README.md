# SlopBrew Launcher

> run unsigned apps on lg devices

## what is this

slopbrew is a launcher thingy that lets you run your own apps on m1appy 
## controls

- **up/down** - scroll through apps
- **left** - dumps memory or something (idk i just put it there)
- **ok** - runs the app

## how to make an app

### 1. get the sdk

go find it in the lg open source repository. idk where exactly just look around

### 2. compile your app

make your app with the sdk and compile it

### 3. folder structure

put your app on a usb drive like this:

```
/mnt/usb1/Drive1/homebrew/
├── your_app/
│   ├── manifest.xml
│   ├── your_app_executable
│   └── icon.png (64x64)
```

### 4. manifest.xml

copy this and change the values:

```
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<app_content>
    <app_ver>1.0</app_ver>
    <file_name>your_app</file_name>
    <icon>icon.png</icon>
    <alias>Your App</alias>
    <title>Your App</title>
    <description>Your app description</description>
</app_content>
```

## known issues
- memory dump feature might do nothing or crash your device

## troubleshooting

if it doesnt work:

- check your folder path is right
- make sure the xml is valid
- idk man figure it out

## warning

this is for testing only. if you brick your device thats on you not me

---

made with ai because i gave up trying to understand directfb
