# Talking with AtariVox

The AtariVox is a SpeakJet speech chip on the right joystick port. You send
it allophone codes; it speaks them.

## A phrase

```json
{ "type": "phrase", "name": "ready", "text": "ready, go" }
```

The asset compiler converts the text with a dictionary of common game words
(`ready`, `go`, `game`, `over`, `stage`, `clear`, `warning`, `bonus`,
numbers and more). For other words it applies letter rules, which give a
draft. Open the phrase in VCS Studio, press *Convert text*, then remove codes
by clicking them and add better ones from the allophone palette; each
button shows an example word. Or write the codes yourself:

```json
{ "type": "phrase", "name": "hello", "codes": ["HE", "EH", "LO", "OWWW"] }
```

## Speaking

```c
if (avox_present()) avox_say(PHRASE_READY);
```

`avox_present()` turns true once the SpeakJet READY line has been seen, so
a console without an AtariVox stays silent instead of sending bytes to a
joystick. Other calls:

```c
avox_busy();         /* bytes still queued */
avox_stop();         /* drop the queue and reset the SpeakJet */
avox_speed(80);      /* 0..127, applies to what follows */
avox_pitch(60);
avox_volume(100);
```

## How it works

The ARM cannot touch the console's ports. `avox_say()` puts bytes in a
128-byte queue; each frame, the runtime asks the 6507 to send the next one.
The 6507 checks READY and sends the byte at 19200 baud from a cycle-counted
loop in OVERSCAN (`a26_serial_byte` in `sdk/6507/a26_kernel.asm`), about 8.6
scanlines. Sixty bytes per second is several times the speaking rate, so
the queue drains as fast as the SpeakJet talks.

The built-in player shows the codes it receives; Stella emulates the port but
not the voice, so listen on the real device.

## Without an AtariVox

Most players have no AtariVox. Record the phrase (or make it with
`espeak-ng -w voice/ready.wav "ready, go"`) and add it to the asset:

```json
{ "type": "phrase", "name": "ready", "text": "ready, go", "wav": "voice/ready.wav" }
```

Then use `speak()` instead of `avox_say()`:

```c
speak(PHRASE_READY);     /* AtariVox if present, digital sample otherwise */
```

The sample plays through the CDFJ sample mode, 4 bits at 6 kHz (about
3 KB of ROM per second). Hear it first with `a26 voice voice/ready.wav`
(writes `voice/ready_4bit.wav`) or with *Play sample* in the phrase editor.
While it plays, the melody channel pauses. The shooter template speaks its
four phrases this way.

---
(c) 2026 JCV Games
