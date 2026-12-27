# Moving projects between devices

[User guide](README.md) › Moving projects between devices

Projects are saved on the device you made them on. To back them up, share
them, or carry on working on another device, use **project files** or the
**cloud**.

## Project files (`.c64pad`)

A `.c64pad` file holds a whole project: every sprite set, charset and map,
the project's details and its palette. It doesn't include tracing images,
which stay on the device.

**To export a project**, either:

- on **My Projects**, open the project's **⋮** menu and choose **Export**, or
- on the **Project Worksheet**, tap **Transfer → Export**.

You choose where to save it.

**To import a project**, tap **Transfer → Import** on My Projects and pick
the file. The project opens straight away.

If this device already has that project, C64-Pad asks what to do. It shows
when each version was edited, and what would change or be deleted:

- **Replace** puts the file in place of this device's version. It's still
  the same project, so if it's in the cloud, **Save to cloud** updates it
  there.
- **Keep both** leaves this device's version alone and adds the file as a
  separate project called "… (imported)".

C64-Pad also says whether replacing is safe. A file remembers the versions
it was made from, so if you export a project, work on it on another device
and bring it back, C64-Pad can tell that nothing has changed here since. If
this device's version may have changes the file doesn't, it warns you first.
Files last saved by an older C64-Pad don't have that record, so they always
get the warning: check the dates and the list of changes.

**To put an "(imported)" copy back into its original**, open the copy's
**⋮** menu and choose **Replace "…" with this…**. The original gets the
copy's contents and the copy is removed. It works for "(cloud)" copies too.

To bring just _some_ of another project's sprite sets, charsets or screens
into the one you're working on, use
[Transfer → From project](02-projects.md#from-another-project) instead.

## The cloud

The cloud keeps projects in your own online storage, so each of your devices
can open them without passing files around. It's part of
[Pro](00-installing.md#free-and-pro). Choose one of:

- **Google Drive**: projects go in a folder in your Drive, as `.c64pad`
  files. C64-Pad can only see the files it made there.
- **Dropbox**: projects go in C64-Pad's own folder in your Dropbox, under
  _Apps_. C64-Pad can't see anything else in your Dropbox.
- **DigitalOcean Space**: for people who run their own storage. You enter
  the Space's region, name, a folder and an access key, which are kept only
  on this device. The Space needs setting up once first: see
  [Setting up a DigitalOcean Space](#setting-up-a-digitalocean-space).

Some builds of C64-Pad don't have Google Drive or Dropbox set up; the
settings say so if that's the case.

### Setting it up

1. On **My Projects**, tap **Transfer → Cloud**, then **Settings**.
2. Choose where to keep projects and sign in (or enter the Space's details).
3. Tap **Use Google Drive**, **Use Dropbox** or **Save and use this Space**.

Do the same on each device, with the same account. **Sign out**, **Switch
account** and **Forget on this device** are in the same place.

### Setting up a DigitalOcean Space

Google Drive and Dropbox only need you to sign in. A Space is your own
storage, so it needs three things once, in the
[DigitalOcean control panel](https://cloud.digitalocean.com):

1. **A Space** (under _Spaces Object Storage_): private, in any region. Note
   its **region** (such as `lon1` or `nyc3`) and its **name**.
2. **An access key** (_Spaces Object Storage → Access Keys_), limited to that
   Space, with read, write and delete. Note the **key** and the **secret**:
   the secret is only shown once.
3. **Permission for the apps to reach it**, called CORS: open the Space's
   **Settings**, and under **CORS** add a rule with:

   | Setting         | Value                  |
   | --------------- | ---------------------- |
   | Origin          | `https://localhost`    |
   | Allowed methods | GET, PUT, DELETE, HEAD |
   | Allowed headers | `*`                    |

   Then add the same rule again with the origin `app://c64-pad`. The first
   is for the Android app, the second for the desktop app; add the ones you
   use.

Then in C64-Pad, choose **DigitalOcean Space** in the cloud settings, enter
the region, the Space's name, a folder name (any; projects go in it) and the
key and secret, and tap **Save and use this Space**. If C64-Pad says it
couldn't reach the Space, check those details and the CORS rule.

Keep the key to yourself: anyone with it can read and change the Space.

### Nothing syncs by itself

C64-Pad never uploads or downloads in the background. You decide when:

- **Save to cloud** (a project's **⋮** menu on My Projects) uploads this
  device's copy.
- **Transfer → Cloud** lists the projects in the cloud. **Open** opens one
  that's on this device too; **Download** brings one this device doesn't
  have yet.
- **Update from cloud** (on a project's ⋮ menu) appears when the cloud copy
  is newer.
- **Discard changes…** (on a project's ⋮ menu) replaces this device's copy
  with the cloud copy, throwing away changes made here since.

The cloud list also has **Refresh**, and a delete button for removing a
project from the cloud. Deleting from the cloud keeps the copies on your
devices.

### Sync status

Once the cloud is set up, each project card on My Projects says how it
compares with the cloud:

| Status                   | Meaning                                                         |
| ------------------------ | --------------------------------------------------------------- |
| **Up to date**           | This device and the cloud have the same copy.                   |
| **Newer on this device** | You've changed it here since it was saved to the cloud.         |
| **Newer in the cloud**   | Another device has saved a newer copy.                          |
| **Changed on both**      | It's been changed here _and_ elsewhere since they were in step. |
| **Not in the cloud**     | It's only on this device.                                       |

### When both sides have changed

Each device remembers the version it last saved or opened, so it can tell
which side changed. If saving or opening would throw away changes the other
side has, C64-Pad asks first:

- **Saving**: _Replace the cloud copy?_ **Replace cloud copy** overwrites it
  with this device's copy.
- **Opening**: _Replace this device's copy?_ **Replace** takes the cloud
  copy; **Keep both** keeps this device's copy and adds the cloud copy as a
  separate project called "… (cloud)".

If you're not sure, choose **Keep both**: you can compare the two and copy
across what you need with
[Transfer → From project](02-projects.md#from-another-project).

---

Previous: [Run and export](08-run-and-export.md) · Next:
[C64 graphics basics](10-c64-graphics-basics.md)
