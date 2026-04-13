// Export analyzed functions that reference selected code or data addresses.
// @category OpenNFS
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashSet;

public class ExportReferences extends GhidraScript {
 public void run() throws Exception {
  String[] args=getScriptArgs();
  Path output=Path.of(args[0]); Files.createDirectories(output);
  DecompInterface decompiler=new DecompInterface(); decompiler.openProgram(currentProgram);
  var exported=new HashSet<String>();
  try {
   for(int i=1;i<args.length;++i) {
    var address=toAddr(Long.decode(args[i]));
    for(var reference:getReferencesTo(address)) {
     var function=getFunctionContaining(reference.getFromAddress());
     if(function==null) { println("No function at reference "+reference.getFromAddress()); continue; }
     println(address+" <- "+reference.getFromAddress()+" in "+function.getEntryPoint());
     if(!exported.add(function.getEntryPoint().toString())) continue;
     var result=decompiler.decompileFunction(function,60,monitor);
     if(!result.decompileCompleted()) throw new IllegalStateException(result.getErrorMessage());
     Files.writeString(output.resolve(function.getEntryPoint()+".c"),result.getDecompiledFunction().getC());
    }
   }
  } finally {decompiler.dispose();}
 }
}
