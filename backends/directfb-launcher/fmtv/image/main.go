// SPDX-License-Identifier: GPL-2.0-or-later
// Bounded PNG/JPEG -> native ARGB asset converter. No networking or exec.
package main

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"image"
	_ "image/jpeg"
	_ "image/png"
	"io"
	"os"
	"path/filepath"
	"strconv"
	"syscall"
)

func convert(src, dest string, width, height int) error {
	if width < 1 || width > 1920 || height < 1 || height > 1080 {
		return fmt.Errorf("invalid output dimensions")
	}
	fd, err := syscall.Open(src, syscall.O_RDONLY|syscall.O_NOFOLLOW|syscall.O_NONBLOCK, 0)
	if err != nil {
		return err
	}
	f := os.NewFile(uintptr(fd), src)
	defer f.Close()
	st, err := f.Stat()
	if err != nil || !st.Mode().IsRegular() || st.Size() > 4*1024*1024 {
		return fmt.Errorf("invalid input file")
	}
	data, err := io.ReadAll(io.LimitReader(f, 4*1024*1024+1))
	if err != nil || len(data) > 4*1024*1024 {
		return fmt.Errorf("input limit")
	}
	out, err := renderAsset(data, width, height)
	if err != nil {
		return err
	}
	tmp, err := os.CreateTemp(filepath.Dir(dest), ".rgba-")
	if err != nil {
		return err
	}
	name := tmp.Name()
	defer os.Remove(name)
	if _, err = tmp.Write(out); err == nil {
		err = tmp.Sync()
	}
	closeErr := tmp.Close()
	if err != nil {
		return err
	}
	if closeErr != nil {
		return closeErr
	}
	return os.Rename(name, dest)
}

// The stream mode lets supervision pass bounded image bytes without granting
// the decoder access to privileged source paths or publishing unchecked output.
func renderAsset(data []byte, width, height int) ([]byte, error) {
	if width < 1 || width > 1920 || height < 1 || height > 1080 || len(data) > 4*1024*1024 {
		return nil, fmt.Errorf("image limit")
	}
	config, _, err := image.DecodeConfig(bytes.NewReader(data))
	if err != nil {
		return nil, err
	}
	if config.Width < 1 || config.Height < 1 || config.Width > 4096 || config.Height > 4096 || int64(config.Width)*int64(config.Height) > 4*1024*1024 {
		return nil, fmt.Errorf("decoded image limit")
	}
	img, _, err := image.Decode(bytes.NewReader(data))
	if err != nil {
		return nil, err
	}
	// Preserve aspect ratio. Native presentation chooses the destination rectangle.
	if width*config.Height > height*config.Width {
		width = height * config.Width / config.Height
	} else {
		height = width * config.Height / config.Width
	}
	if width < 1 {
		width = 1
	}
	if height < 1 {
		height = 1
	}
	out := make([]byte, 12+width*height*4)
	copy(out, "FRA1")
	binary.LittleEndian.PutUint32(out[4:], uint32(width))
	binary.LittleEndian.PutUint32(out[8:], uint32(height))
	bounds := img.Bounds()
	for y := 0; y < height; y++ {
		for x := 0; x < width; x++ {
			r, g, b, a := img.At(bounds.Min.X+x*config.Width/width, bounds.Min.Y+y*config.Height/height).RGBA()
			// image.Color.RGBA is premultiplied; the rasterizer expects straight alpha.
			if a > 0 {
				r = r * 65535 / a
				g = g * 65535 / a
				b = b * 65535 / a
			}
			binary.LittleEndian.PutUint32(out[12+(y*width+x)*4:], uint32(a>>8)<<24|uint32(r>>8)<<16|uint32(g>>8)<<8|uint32(b>>8))
		}
	}
	return out, nil
}
func main() {
	parent := os.Getppid()
	if _, _, err := syscall.RawSyscall6(syscall.SYS_PRCTL, 1, uintptr(syscall.SIGTERM), 0, 0, 0, 0); err != 0 || parent <= 1 || os.Getppid() != parent {
		os.Exit(125)
	}
	if len(os.Args) == 4 && os.Args[1] == "--stdio" {
		w, e := strconv.Atoi(os.Args[2])
		h, e2 := strconv.Atoi(os.Args[3])
		if e != nil || e2 != nil {
			os.Exit(2)
		}
		data, err := io.ReadAll(io.LimitReader(os.Stdin, 4*1024*1024+1))
		if err != nil {
			os.Exit(1)
		}
		out, err := renderAsset(data, w, h)
		if err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		if _, err = os.Stdout.Write(out); err != nil {
			os.Exit(1)
		}
		return
	}
	if len(os.Args) != 5 {
		fmt.Fprintln(os.Stderr, "image-asset INPUT OUTPUT MAX-WIDTH MAX-HEIGHT")
		os.Exit(2)
	}
	w, e := strconv.Atoi(os.Args[3])
	h, e2 := strconv.Atoi(os.Args[4])
	if e != nil || e2 != nil {
		os.Exit(2)
	}
	if err := convert(os.Args[1], os.Args[2], w, h); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
