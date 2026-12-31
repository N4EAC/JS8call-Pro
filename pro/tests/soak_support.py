"""Bounded, optional process-memory sampling for Pro's offline soak runner."""
import subprocess


def read_rss(pid, query=subprocess.check_output):
    try:
        value = int(query(['ps', '-o', 'rss=', '-p', str(pid)],
                          text=True, timeout=2).strip())
        return value if value >= 0 else None
    except (OSError, ValueError, subprocess.CalledProcessError,
            subprocess.TimeoutExpired):
        # Containment may prohibit process execution/inspection. Missing samples
        # are unavailable measurements, never zero-RSS or a passed growth check.
        return None
