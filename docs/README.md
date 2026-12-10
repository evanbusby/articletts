# Demo media

This folder is a placeholder for the demo recording linked from the main README.

Nothing here has been recorded yet. To add it:

**Terminal GIF** (shows the progress bar and summary):

```bash
# with asciinema + agg, or any terminal recorder you like
asciinema rec docs/demo.cast -c "build/narrate examples/sample_article.html -o /tmp/demo.wav --backend fake --no-cache"
agg docs/demo.cast docs/demo.gif
```

**Audio sample** (needs a real voice, see "Model setup" in the README):

```bash
scripts/download_model.sh
build/narrate examples/sample_article.html -o docs/sample.mp3 --title "Lighthouse Keeping"
```

Check the license of the voice you used before publishing audio, then link `docs/demo.gif` and
`docs/sample.mp3` from the README. Keep large binaries out of git history if you can (for example,
attach them to a release instead).
