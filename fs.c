// ============================================================================
// fs.c - user FileSytem API
// ============================================================================

#include "bfs.h"
#include "fs.h"

// ============================================================================
// Close the file currently open on file descriptor 'fd'.
// ============================================================================
i32 fsClose(i32 fd) { 
  i32 inum = bfsFdToInum(fd);
  bfsDerefOFT(inum);
  return 0; 
}



// ============================================================================
// Create the file called 'fname'.  Overwrite, if it already exsists.
// On success, return its file descriptor.  On failure, EFNF
// ============================================================================
i32 fsCreate(str fname) {
  i32 inum = bfsCreateFile(fname);
  if (inum == EFNF) return EFNF;
  return bfsInumToFd(inum);
}



// ============================================================================
// Format the BFS disk by initializing the SuperBlock, Inodes, Directory and 
// Freelist.  On succes, return 0.  On failure, abort
// ============================================================================
i32 fsFormat() {
  FILE* fp = fopen(BFSDISK, "w+b");
  if (fp == NULL) FATAL(EDISKCREATE);

  i32 ret = bfsInitSuper(fp);               // initialize Super block
  if (ret != 0) { fclose(fp); FATAL(ret); }

  ret = bfsInitInodes(fp);                  // initialize Inodes block
  if (ret != 0) { fclose(fp); FATAL(ret); }

  ret = bfsInitDir(fp);                     // initialize Dir block
  if (ret != 0) { fclose(fp); FATAL(ret); }

  ret = bfsInitFreeList();                  // initialize Freelist
  if (ret != 0) { fclose(fp); FATAL(ret); }

  ret = bfsInitOFT();                  	   // initialize OFT
  if (ret != 0) { fclose(fp); FATAL(ret); }

  fclose(fp);
  return 0;
}


// ============================================================================
// Mount the BFS disk.  It must already exist
// ============================================================================
i32 fsMount() {
  FILE* fp = fopen(BFSDISK, "rb");
  if (fp == NULL) FATAL(ENODISK);           // BFSDISK not found
  fclose(fp);
  return 0;
}



// ============================================================================
// Open the existing file called 'fname'.  On success, return its file 
// descriptor.  On failure, return EFNF
// ============================================================================
i32 fsOpen(str fname) {
  i32 inum = bfsLookupFile(fname);        // lookup 'fname' in Directory
  if (inum == EFNF) return EFNF;
  return bfsInumToFd(inum);
}



// ============================================================================
// Read 'numb' bytes of data from the cursor in the file currently fsOpen'd on
// File Descriptor 'fd' into 'buf'.  On success, return actual number of bytes
// read (may be less than 'numb' if we hit EOF).  On failure, abort
// ============================================================================
i32 fsRead(i32 fd, i32 numb, void* buf) {

  i32 inum = bfsFdToInum(fd); // Get file's inode number
  i32 ofte = bfsFindOFTE(inum); // Get open file table entry
  i32 curs = g_oft[ofte].curs; // Get current cursor position
  i32 startFileBlockNum = curs / BYTESPERBLOCK; //Set starting file block number
  i32 endFileBlockNum = (curs + numb - 1) / BYTESPERBLOCK; //Set end file block number based on number of bytes and cursor position
  i32 fileSize = bfsGetSize(inum);

  //prevent EOF read
  if (curs + numb > fileSize)
  {
    numb = fileSize - curs;
    endFileBlockNum = fileSize / BYTESPERBLOCK;
  }

  i8 bioBuf[BYTESPERBLOCK]; //Used to return block data
  i32 actualNumBytesRead = 0; //Tracks number of bytes read

  for (i32 fbn = startFileBlockNum; fbn <= endFileBlockNum; fbn++)
  {
    i32 dbn = bfsFbnToDbn(inum, fbn); //get disk block number

    if (dbn == ENODBN) //if dbn not allocated, return bytes read
    {
      return actualNumBytesRead;
    }

    bfsRead(inum, fbn, bioBuf); //read block data into bio buffer

    i32 offset; //calculates offset for starting block, set to 0 otherwise
    if (fbn == startFileBlockNum)
    {
      offset = curs % BYTESPERBLOCK;
    }
    else
    {
      offset = 0;
    }

    i32 bytesToCopy; //copy 512 bytes, if end block number, calculate partial block copy
    if (fbn == endFileBlockNum)
    {
      bytesToCopy = numb - actualNumBytesRead;
    }
    else
    {
      bytesToCopy = BYTESPERBLOCK;
    }

    memcpy(buf + actualNumBytesRead, bioBuf + offset, bytesToCopy); //copy bio buffer bytes to user buffer
    actualNumBytesRead += bytesToCopy; //update how many bytes have been read
    g_oft[ofte].curs += bytesToCopy;//update cursor position
  }
  return actualNumBytesRead;
}

// ============================================================================
// Move the cursor for the file currently open on File Descriptor 'fd' to the
// byte-offset 'offset'.  'whence' can be any of:
//
//  SEEK_SET : set cursor to 'offset'
//  SEEK_CUR : add 'offset' to the current cursor
//  SEEK_END : add 'offset' to the size of the file
//
// On success, return 0.  On failure, abort
// ============================================================================
i32 fsSeek(i32 fd, i32 offset, i32 whence) {

  if (offset < 0) FATAL(EBADCURS);
 
  i32 inum = bfsFdToInum(fd);
  i32 ofte = bfsFindOFTE(inum);
  
  switch(whence) {
    case SEEK_SET:
      g_oft[ofte].curs = offset;
      break;
    case SEEK_CUR:
      g_oft[ofte].curs += offset;
      break;
    case SEEK_END: {
        i32 end = fsSize(fd);
        g_oft[ofte].curs = end + offset;
        break;
      }
    default:
        FATAL(EBADWHENCE);
  }
  return 0;
}



// ============================================================================
// Return the cursor position for the file open on File Descriptor 'fd'
// ============================================================================
i32 fsTell(i32 fd) {
  return bfsTell(fd);
}



// ============================================================================
// Retrieve the current file size in bytes.  This depends on the highest offset
// written to the file, or the highest offset set with the fsSeek function.  On
// success, return the file size.  On failure, abort
// ============================================================================
i32 fsSize(i32 fd) {
  i32 inum = bfsFdToInum(fd);
  return bfsGetSize(inum);
}



// ============================================================================
// Write 'numb' bytes of data from 'buf' into the file currently fsOpen'd on
// filedescriptor 'fd'.  The write starts at the current file offset for the
// destination file.  On success, return 0.  On failure, abort
// ============================================================================
i32 fsWrite(i32 fd, i32 numb, void* buf) {
  i32 inum = bfsFdToInum(fd); // Get file's inode number
  i32 ofte = bfsFindOFTE(inum); // Get open file table entry
  i32 curs = g_oft[ofte].curs; // Get current cursor position
  i8 bioBuf[BYTESPERBLOCK * 4]; //Used to return block data
  i32 actualNumBytesWritten = 0; //Tracks number of bytes written
  int file_extended = 0; //tracks if file was extended

  while (actualNumBytesWritten < numb)
  {
    i32 currentFbn = (curs + actualNumBytesWritten) / BYTESPERBLOCK; //get current file block number
    i32 dbn = bfsFbnToDbn(inum, currentFbn); //get corresponding disk block number
    
    if (dbn != ENODBN) //if dbn allocated, read data into buffer
    {
      bfsRead(inum, currentFbn, bioBuf);
    }
    else //else, allocate a free block
    {
      dbn = bfsAllocBlock(inum, currentFbn);
      if (dbn == ENODBN)
      {
        FATAL(ENODBN);
      }
      file_extended = 1; //flag file as extended
      memset(bioBuf, 0, BYTESPERBLOCK); //zero out new block buffer
    }

    i32 offset = (curs + actualNumBytesWritten) % BYTESPERBLOCK; //calculate offset

    i32 bytesToWrite = numb - actualNumBytesWritten; //calculate bytes to write
    if (bytesToWrite > BYTESPERBLOCK - offset) 
    {
      bytesToWrite = BYTESPERBLOCK - offset; //limit write to remaining space in the block
    }
    
    memcpy(bioBuf + offset, buf + actualNumBytesWritten, bytesToWrite); //copy data into buffer
    bioWrite(dbn, bioBuf); //write buffer to current disk block

    actualNumBytesWritten += bytesToWrite; //update actual bytes written count
    g_oft[ofte].curs += bytesToWrite; //update cursor position

  }

  if (file_extended == 1) //update file size if extended
  {
    bfsSetSize(inum, g_oft[ofte].curs);
  }
  return 0;
}
