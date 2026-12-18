package hostyarg

import (
	"fmt"
	"io"
	"os"
	"testing"

	"github.com/yarg-lang/yarg-lang/hostyarg/internal/deviceimage"
	"github.com/yarg-lang/yarg-lang/hostyarg/internal/target"
)

func sourceFileName(target target.Target) string {
	return fmt.Sprintf("yarg-lang-%s-0.3.0.uf2", target.Name)
}

func copyFile(src, dst string) (int64, error) {
	sourceFile, err := os.Open(src)
	if err != nil {
		return 0, err
	}
	defer sourceFile.Close()

	destinationFile, err := os.Create(dst)
	if err != nil {
		return 0, err
	}
	defer destinationFile.Close()

	return io.Copy(destinationFile, sourceFile)
}

func TestLs(t *testing.T) {

	target := target.All["pico"]
	fname := fmt.Sprintf("testdata/yarg-lang-%s-ls.uf2", target.Name)

	_, err := copyFile("testdata/"+sourceFileName(target), fname)
	if err != nil {
		t.Fatalf("copyFile failed: %v", err)
	}
	defer os.Remove(fname)

	deviceimage.CmdLs(target, fname, ".", false)
	deviceimage.CmdLs(target, fname, ".", true)
}

func TestCopyFile(t *testing.T) {

	os.Chdir("testdata")
	defer os.Chdir("../")

	target := target.All["pico"]

	fname := fmt.Sprintf("yarg-lang-%s-copy.uf2", target.Name)
	_, err := copyFile(sourceFileName(target), fname)
	if err != nil {
		t.Fatalf("copyFile failed: %v", err)
	}
	defer os.Remove(fname)

	err = deviceimage.CmdCp(target, fname, "fresh_cheese.ya", "copy_of_fresh_cheese.ya")
	if err != nil {
		t.Fatalf("deviceimage.CmdCp unexpected error: %v", err)
	}
	err = deviceimage.CmdLs(target, fname, ".", false)
	if err != nil {
		t.Fatalf("deviceimage.CmdLs unexpected error: %v", err)
	}
	err = deviceimage.CmdCp(target, fname, "stale_cheese.ya", "copy_of_fresh_cheese.ya")
	if err != nil {
		t.Fatalf("deviceimage.CmdCp unexpected error: %v", err)
	}
	err = deviceimage.CmdLs(target, fname, ".", true)
	if err != nil {
		t.Fatalf("deviceimage.CmdLs unexpected error: %v", err)
	}
}

func TestMkdir(t *testing.T) {

	os.Chdir("testdata")
	defer os.Chdir("../")

	target := target.All["pico"]

	fname := fmt.Sprintf("yarg-lang-%s-md.uf2", target.Name)
	_, err := copyFile(sourceFileName(target), fname)
	if err != nil {
		t.Fatalf("copyFile failed: %v", err)
	}
	defer os.Remove(fname)

	err = deviceimage.CmdMkdir(target, fname, "cheese")
	if err != nil {
		t.Fatalf("deviceimage.CmdMkdir unexpected error: %v", err)
	}
	err = deviceimage.CmdLs(target, fname, ".", true)
	if err != nil {
		t.Fatalf("deviceimage.CmdLs unexpected error: %v", err)
	}
}

func TestFormat(t *testing.T) {

	target := target.All["pico"]

	fname := "testdata/yarg-lang-pico-format.uf2"
	_, err := copyFile("testdata/"+sourceFileName(target), fname)
	if err != nil {
		t.Fatalf("copyFile failed: %v", err)
	}

	e := deviceimage.Cmdformat(target, fname, false)
	if e != nil {
		os.Remove(fname)
		t.Fatalf("unexpected error: %v", e)
	}

	os.Remove(fname)

	e = deviceimage.Cmdformat(target, "testdata/nonexistent.uf2", false)
	if e == nil {
		t.Fatalf("expected error, got nil")
	}
	if !os.IsNotExist(e) {
		t.Fatalf("expected not exist error, got %v", e)
	}

	e = deviceimage.Cmdformat(target, "testdata/nonexistent.uf2", true)
	if e != nil {
		t.Fatalf("unexpected error: %v", e)
	}
	os.Remove("testdata/nonexistent.uf2")
}

func TestFileSequence(t *testing.T) {

	target := target.All["pico"]

	targetfname := fmt.Sprintf("yarg-lang-%s-sequence.uf2", target.Name)
	_, err := copyFile("testdata/"+sourceFileName(target), "testdata/"+targetfname)
	if err != nil {
		t.Fatalf("copyFile failed: %v", err)
	}
	defer os.Remove("testdata/" + targetfname)

	deviceimage.Cmdformat(target, "testdata/"+targetfname, false)
	os.Chdir("testdata")
	deviceimage.CmdCp(target, targetfname, "fresh_cheese.ya", "fresh_cheese.ya")
	os.Chdir("../")

	deviceimage.CmdLs(target, "testdata/"+targetfname, ".", false)
}
