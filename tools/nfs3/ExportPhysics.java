// Export local reverse-engineering evidence; generated output is not source code.
// @category OpenNFS
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.program.model.listing.Function;
import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.Path;

public class ExportPhysics extends GhidraScript {
    public void run() throws Exception {
        String[] args = getScriptArgs();
        Path output = Path.of(args[0]);
        Files.createDirectories(output);
        DecompInterface decompiler = new DecompInterface();
        decompiler.openProgram(currentProgram);
        try (PrintWriter index = new PrintWriter(output.resolve("functions.tsv").toFile())) {
            for (Function function : currentProgram.getFunctionManager().getFunctions(true)) {
                if (monitor.isCancelled()) break;
                long address = function.getEntryPoint().getOffset();
                index.println(function.getEntryPoint() + "\t" + function.getName());
                if (args.length > 1 && address >= Long.decode(args[1]) && address <= Long.decode(args[2])) {
                    var result = decompiler.decompileFunction(function, 60, monitor);
                    if (result.decompileCompleted()) {
                        Files.writeString(output.resolve(function.getEntryPoint() + ".c"), result.getDecompiledFunction().getC());
                    }
                }
            }
        } finally { decompiler.dispose(); }
        try (PrintWriter strings = new PrintWriter(output.resolve("strings.tsv").toFile())) {
            for (var data : currentProgram.getListing().getDefinedData(true)) {
                if (!(data.getValue() instanceof String)) continue;
                strings.print(data.getAddress() + "\t" + data.getValue().toString().replace('\n', ' '));
                for (var ref : getReferencesTo(data.getAddress())) strings.print("\t" + ref.getFromAddress());
                strings.println();
            }
        }
    }
}
