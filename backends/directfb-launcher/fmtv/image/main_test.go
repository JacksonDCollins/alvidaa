package main

import (
 "bytes"
 "encoding/binary"
 "image"
 "image/color"
 "image/png"
 "os"
 "path/filepath"
 "testing"
)
func TestRenderAsset(t *testing.T) {
 var input bytes.Buffer
 img:=image.NewNRGBA(image.Rect(0,0,2,1));img.SetNRGBA(0,0,color.NRGBA{G:255,A:128})
 if err:=png.Encode(&input,img);err!=nil{t.Fatal(err)}
 out,err:=renderAsset(input.Bytes(),96,96);if err!=nil{t.Fatal(err)}
 if string(out[:4])!="FRA1"||binary.LittleEndian.Uint32(out[4:])!=96||binary.LittleEndian.Uint32(out[8:])!=48||len(out)!=12+96*48*4{t.Fatal("stream dimensions")}
 if binary.LittleEndian.Uint32(out[12:])!=0x8000ff00{t.Fatal("stream alpha")}
 for _,data:=range [][]byte{nil,[]byte("not an image"),make([]byte,4*1024*1024+1)}{if _,err:=renderAsset(data,96,96);err==nil{t.Fatal("accepted invalid stream")}}
 if _,err:=renderAsset(input.Bytes(),0,96);err==nil{t.Fatal("accepted invalid dimensions")}
}
func TestConvert(t *testing.T) {
 dir:=t.TempDir();src:=filepath.Join(dir,"input.png");dest:=filepath.Join(dir,"output.rgba")
 img:=image.NewNRGBA(image.Rect(0,0,2,2));img.SetNRGBA(0,0,color.NRGBA{R:255,A:128})
 f,err:=os.Create(src);if err!=nil{t.Fatal(err)};if err=png.Encode(f,img);err!=nil{t.Fatal(err)};f.Close()
 if err=convert(src,dest,20,10);err!=nil{t.Fatal(err)}
 b,err:=os.ReadFile(dest);if err!=nil{t.Fatal(err)}
 if string(b[:4])!="FRA1"||binary.LittleEndian.Uint32(b[4:])!=10||binary.LittleEndian.Uint32(b[8:])!=10||len(b)!=412{t.Fatal("invalid native dimensions")}
 if binary.LittleEndian.Uint32(b[12:])!=0x80ff0000{t.Fatalf("not straight alpha: %x",b[12:16])}
 st,_:=os.Stat(dest);if st.Mode().Perm()!=0600{t.Fatal("unsafe image permissions")}
 if err=convert(src,dest,1921,10);err==nil{t.Fatal("accepted oversized output")}
 link:=filepath.Join(dir,"link");if err=os.Symlink(src,link);err!=nil{t.Fatal(err)}
 if err=convert(link,dest,20,10);err==nil{t.Fatal("followed symlink")}
 if err=convert(dir,dest,20,10);err==nil{t.Fatal("accepted directory")}
}
