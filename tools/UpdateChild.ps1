if (-not ('MevrGuardedChild' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
using System.ComponentModel;
public static class MevrGuardedChild {
    [StructLayout(LayoutKind.Sequential)] struct BasicLimit { public long PerProcess,PerJob; public uint Flags; public UIntPtr Minimum,Maximum; public uint Active; public UIntPtr Affinity; public uint Priority,Scheduling; }
    [StructLayout(LayoutKind.Sequential)] struct IoCounters { public ulong ReadOps,WriteOps,OtherOps,ReadBytes,WriteBytes,OtherBytes; }
    [StructLayout(LayoutKind.Sequential)] struct ExtendedLimit { public BasicLimit Basic; public IoCounters Io; public UIntPtr ProcessMemory,JobMemory,PeakProcess,PeakJob; }
    [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)] struct Startup { public int Size; public string Reserved,Desktop,Title; public int X,Y,XSize,YSize,XChars,YChars,Fill,Flags; public short Show,Reserved2Count; public IntPtr Reserved2,StdIn,StdOut,StdErr; }
    [StructLayout(LayoutKind.Sequential)] struct ProcessInfo { public IntPtr Process,Thread; public int ProcessId,ThreadId; }
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern IntPtr CreateJobObject(IntPtr attributes,string name);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool SetInformationJobObject(IntPtr job,int info,ref ExtendedLimit value,uint length);
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool CreateProcess(string app,StringBuilder command,IntPtr pa,IntPtr ta,bool inherit,uint flags,IntPtr environment,string directory,ref Startup startup,out ProcessInfo process);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool AssignProcessToJobObject(IntPtr job,IntPtr process);
    [DllImport("kernel32.dll",SetLastError=true)] static extern uint ResumeThread(IntPtr thread);
    [DllImport("kernel32.dll",SetLastError=true)] static extern uint WaitForSingleObject(IntPtr handle,uint milliseconds);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetExitCodeProcess(IntPtr process,out uint code);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool TerminateProcess(IntPtr process,uint code);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
    static string Quote(string s) { var b=new StringBuilder("\""); int n=0; foreach(char c in s) { if(c=='\\') { n++; continue; } if(c=='\"') { b.Append('\\',n*2+1); b.Append(c); n=0; continue; } b.Append('\\',n); n=0; b.Append(c); } b.Append('\\',n*2); b.Append('"'); return b.ToString(); }
    public static int Run(string executable,string[] arguments) {
        IntPtr job=CreateJobObject(IntPtr.Zero,null); if(job==IntPtr.Zero) throw new Win32Exception(Marshal.GetLastWin32Error());
        ProcessInfo p=new ProcessInfo(); bool resumed=false;
        try {
            var limits=new ExtendedLimit(); limits.Basic.Flags=0x2000;
            if(!SetInformationJobObject(job,9,ref limits,(uint)Marshal.SizeOf(typeof(ExtendedLimit)))) throw new Win32Exception(Marshal.GetLastWin32Error());
            var command=new StringBuilder(Quote(executable)); foreach(string arg in arguments) command.Append(' ').Append(Quote(arg));
            var startup=new Startup(); startup.Size=Marshal.SizeOf(typeof(Startup));
            if(!CreateProcess(executable,command,IntPtr.Zero,IntPtr.Zero,false,0x08000004,IntPtr.Zero,null,ref startup,out p)) throw new Win32Exception(Marshal.GetLastWin32Error());
            if(!AssignProcessToJobObject(job,p.Process)) throw new Win32Exception(Marshal.GetLastWin32Error());
            if(ResumeThread(p.Thread)==0xffffffff) throw new Win32Exception(Marshal.GetLastWin32Error()); resumed=true;
            if(WaitForSingleObject(p.Process,0xffffffff)!=0) throw new Win32Exception(Marshal.GetLastWin32Error());
            uint exit; if(!GetExitCodeProcess(p.Process,out exit)) throw new Win32Exception(Marshal.GetLastWin32Error()); return unchecked((int)exit);
        } finally {
            if(p.Process!=IntPtr.Zero && !resumed) TerminateProcess(p.Process,1);
            if(p.Thread!=IntPtr.Zero) CloseHandle(p.Thread); if(p.Process!=IntPtr.Zero) CloseHandle(p.Process); CloseHandle(job);
        }
    }
}
'@
}
function Invoke-MevrGuardedProcess([string]$Executable,[string[]]$Arguments) {
    return [MevrGuardedChild]::Run($Executable,$Arguments)
}
